#include "mdhtml_c.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include <gtest/gtest.h>

namespace {

struct MetricCounters {
  std::atomic<int> resolve{0};
  std::atomic<int> measure{0};
};

int ResolveFamilyCallback(void* user_data, const char* css_list, char* buffer,
                          size_t buffer_size) {
  (void)css_list;
  auto* counters = static_cast<MetricCounters*>(user_data);
  ++counters->resolve;
  std::snprintf(buffer, buffer_size, "%s", "C Test Sans");
  return 1;
}

int MeasureCallback(void* user_data, const char* text, const char* family,
                    double size_px, int weight, int italic, double* width,
                    double* ascent, double* descent) {
  (void)family;
  (void)weight;
  (void)italic;
  auto* counters = static_cast<MetricCounters*>(user_data);
  ++counters->measure;
  *width = std::strlen(text) * size_px * 0.5;
  *ascent = size_px * 0.8;
  *descent = size_px * 0.2;
  return 1;
}

const char* FingerprintCallback(void* user_data) {
  (void)user_data;
  return "c-metrics-v1";
}

struct ProgressState {
  std::atomic<int> calls{0};
  std::atomic<int> last_completed{0};
  std::atomic<int> total{0};
};

void ProgressCallback(void* user_data, int completed, int total,
                      int in_flight) {
  (void)in_flight;
  auto* state = static_cast<ProgressState*>(user_data);
  ++state->calls;
  state->last_completed.store(completed);
  state->total.store(total);
}

TEST(MdhtmlCApiTest, RendersDocumentAssetsOutlineAndStats) {
  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  ASSERT_NE(pipeline, nullptr);

  mdhtml_render_options options;
  mdhtml_render_options_init(&options);
  mdhtml_result* result = mdhtml_render(pipeline,
                                        "# Heading\n\nInline $x^2$.\n\n"
                                        "```mermaid\ngraph TD; A-->B;\n```\n",
                                        &options);
  ASSERT_NE(result, nullptr);
  ASSERT_EQ(mdhtml_result_ok(result), 1) << mdhtml_result_error(result);
  EXPECT_EQ(mdhtml_result_cancelled(result), 0);

  const std::string html = mdhtml_result_html(result);
  EXPECT_NE(html.find("qlitemd-asset:"), std::string::npos);
  EXPECT_NE(html.find("class=\"mermaid\""), std::string::npos);

  const size_t asset_count = mdhtml_result_asset_count(result);
  ASSERT_GE(asset_count, 2u);
  for (size_t i = 0; i < asset_count; ++i) {
    EXPECT_NE(mdhtml_result_asset_id(result, i), nullptr);
    EXPECT_NE(mdhtml_result_asset_source(result, i), nullptr);
    EXPECT_NE(mdhtml_result_asset_svg(result, i), nullptr);
    EXPECT_GT(mdhtml_result_asset_width(result, i), 0);
    EXPECT_GT(mdhtml_result_asset_height(result, i), 0);
    const int kind = mdhtml_result_asset_kind(result, i);
    EXPECT_TRUE(kind == 0 || kind == 1);
  }
  EXPECT_EQ(mdhtml_result_asset_kind(result, asset_count), -1);
  EXPECT_EQ(mdhtml_result_asset_id(result, asset_count), nullptr);

  ASSERT_EQ(mdhtml_result_outline_count(result), 1u);
  EXPECT_EQ(mdhtml_result_outline_level(result, 0), 1);
  EXPECT_STREQ(mdhtml_result_outline_text(result, 0), "Heading");
  EXPECT_STREQ(mdhtml_result_outline_anchor(result, 0), "heading");
  EXPECT_STREQ(mdhtml_result_outline_id(result, 0), "h-0");

  mdhtml_stats stats;
  std::memset(&stats, 0, sizeof(stats));
  stats.struct_size = sizeof(stats);
  ASSERT_EQ(mdhtml_result_stats(result, &stats), 1);
  EXPECT_EQ(stats.headings, 1);
  EXPECT_EQ(stats.asset_count, static_cast<int>(asset_count));
  EXPECT_GE(stats.worker_tasks, 3);

  mdhtml_result_destroy(result);
  mdhtml_pipeline_destroy(pipeline);
}

TEST(MdhtmlCApiTest, ReportsAbiAndLibraryVersion) {
  EXPECT_EQ(mdhtml_abi_version(), MDHTML_ABI_VERSION);
  const char* version = mdhtml_version_string();
  ASSERT_NE(version, nullptr);
  EXPECT_NE(std::string(version).find('.'), std::string::npos);
}

TEST(MdhtmlCApiTest, CodeBlockAccessorsMatchCopyLinks) {
  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  ASSERT_NE(pipeline, nullptr);
  mdhtml_result* result =
      mdhtml_render(pipeline, "```cpp\nint x = 1;\n```\n", nullptr);
  ASSERT_NE(result, nullptr);
  ASSERT_EQ(mdhtml_result_ok(result), 1) << mdhtml_result_error(result);
  ASSERT_EQ(mdhtml_result_code_block_count(result), 1u);
  EXPECT_STREQ(mdhtml_result_code_block_id(result, 0), "0");
  EXPECT_STREQ(mdhtml_result_code_block_language(result, 0), "cpp");
  EXPECT_STREQ(mdhtml_result_code_block_code(result, 0), "int x = 1;\n");
  EXPECT_EQ(mdhtml_result_code_block_id(result, 1), nullptr);
  EXPECT_NE(std::string(mdhtml_result_html(result)).find("href=\"copy:0\""),
            std::string::npos);
  mdhtml_result_destroy(result);
  mdhtml_pipeline_destroy(pipeline);
}

TEST(MdhtmlCApiTest, ExposesBlockModelAndFrontMatter) {
  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  ASSERT_NE(pipeline, nullptr);
  mdhtml_render_options options;
  mdhtml_render_options_init(&options);
  mdhtml_result* result = mdhtml_render(pipeline,
                                        "---\n"
                                        "title: 测试\n"
                                        "---\n"
                                        "# H\n\n"
                                        "para **bold**\n\n"
                                        "```mermaid\n"
                                        "sequenceDiagram\n"
                                        "  A->>B: hi\n"
                                        "```\n",
                                        &options);
  ASSERT_NE(result, nullptr);
  ASSERT_EQ(mdhtml_result_ok(result), 1) << mdhtml_result_error(result);

  const size_t blocks = mdhtml_result_block_count(result);
  ASSERT_GE(blocks, 3u);
  bool saw_heading = false;
  bool saw_mermaid = false;
  for (size_t i = 0; i < blocks; ++i) {
    const int kind = mdhtml_result_block_kind(result, i);
    if (kind == 1) {
      saw_heading = true;
      EXPECT_EQ(mdhtml_result_block_level(result, i), 1);
      EXPECT_EQ(mdhtml_result_block_section(result, i), 0);
    }
    if (kind == 8) {
      saw_mermaid = true;
      EXPECT_STREQ(mdhtml_result_block_language(result, i), "mermaid");
      EXPECT_EQ(mdhtml_result_block_mermaid_kind(result, i), 2);
    }
  }
  EXPECT_TRUE(saw_heading);
  EXPECT_TRUE(saw_mermaid);
  EXPECT_EQ(mdhtml_result_block_kind(result, blocks), 0);
  EXPECT_EQ(mdhtml_result_block_language(result, blocks), nullptr);

  ASSERT_EQ(mdhtml_result_front_matter_count(result), 1u);
  EXPECT_STREQ(mdhtml_result_front_matter_key(result, 0), "title");
  EXPECT_STREQ(mdhtml_result_front_matter_value(result, 0), "测试");
  EXPECT_EQ(mdhtml_result_front_matter_key(result, 1), nullptr);
  EXPECT_EQ(std::string(mdhtml_result_html(result)).find("title: 测试"),
            std::string::npos);

  mdhtml_stats stats;
  std::memset(&stats, 0, sizeof(stats));
  stats.struct_size = sizeof(stats);
  ASSERT_EQ(mdhtml_result_stats(result, &stats), 1);
  EXPECT_EQ(stats.blocks, static_cast<int>(blocks));

  mdhtml_result_destroy(result);
  mdhtml_pipeline_destroy(pipeline);
}

TEST(MdhtmlCApiTest, AsyncRenderReportsProgress) {
  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  ASSERT_NE(pipeline, nullptr);
  ProgressState progress;
  mdhtml_job* job = mdhtml_render_async(pipeline,
                                        "# Async\n\n"
                                        "Inline $x^2$.\n\n"
                                        "```cpp\n"
                                        "int a = 1;\n"
                                        "```\n",
                                        nullptr, &ProgressCallback, &progress);
  ASSERT_NE(job, nullptr);
  mdhtml_result* result = mdhtml_job_wait(job);
  ASSERT_NE(result, nullptr);
  ASSERT_EQ(mdhtml_result_ok(result), 1) << mdhtml_result_error(result);
  EXPECT_GE(progress.calls.load(), 1);
  EXPECT_EQ(progress.total.load(), progress.last_completed.load());
  EXPECT_EQ(mdhtml_job_is_finished(job), 1);
  mdhtml_result_destroy(result);
  mdhtml_job_destroy(job);
  mdhtml_pipeline_destroy(pipeline);
}

TEST(MdhtmlCApiTest, AsyncCancelReturnsCancelledResult) {
  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  ASSERT_NE(pipeline, nullptr);
  std::string markdown;
  for (int i = 0; i < 300; ++i) {
    markdown += "```mermaid\ngraph TD; A" + std::to_string(i) + "-->B" +
                std::to_string(i) + ";\n```\n\n";
  }
  mdhtml_job* job = mdhtml_render_async(pipeline, markdown.c_str(), nullptr,
                                        nullptr, nullptr);
  ASSERT_NE(job, nullptr);
  mdhtml_job_cancel(job);
  mdhtml_result* result = mdhtml_job_wait(job);
  ASSERT_NE(result, nullptr);
  EXPECT_EQ(mdhtml_result_cancelled(result), 1);
  EXPECT_EQ(mdhtml_result_ok(result), 0);
  mdhtml_result_destroy(result);
  mdhtml_job_destroy(job);
  mdhtml_pipeline_destroy(pipeline);
}

TEST(MdhtmlCApiTest, AdmonitionModeDefaultsToMpe) {
  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  ASSERT_NE(pipeline, nullptr);
  mdhtml_render_options options;
  mdhtml_render_options_init(&options);
  EXPECT_EQ(options.admonition_mode, MDHTML_ADMONITION_MPE);

  mdhtml_result* mpe =
      mdhtml_render(pipeline, "> [!info] Inline title\n", &options);
  ASSERT_NE(mpe, nullptr);
  ASSERT_EQ(mdhtml_result_ok(mpe), 1) << mdhtml_result_error(mpe);
  const std::string mpe_html = mdhtml_result_html(mpe);
  EXPECT_NE(mpe_html.find("callout-info"), std::string::npos);
  EXPECT_NE(mpe_html.find("Inline title"), std::string::npos);
  mdhtml_result_destroy(mpe);

  options.admonition_mode = MDHTML_ADMONITION_GITHUB;
  mdhtml_result* github =
      mdhtml_render(pipeline, "> [!IMPORTANT]\n> Body.\n", &options);
  ASSERT_NE(github, nullptr);
  ASSERT_EQ(mdhtml_result_ok(github), 1) << mdhtml_result_error(github);
  const std::string github_html = mdhtml_result_html(github);
  EXPECT_NE(github_html.find("admonition-important"), std::string::npos);
  EXPECT_EQ(github_html.find("callout-important"), std::string::npos);
  mdhtml_result_destroy(github);

  mdhtml_pipeline_destroy(pipeline);
}

TEST(MdhtmlCApiTest, MermaidBackendDefaultsToAutoAndToleratesUnknown) {
  mdhtml_render_options options;
  mdhtml_render_options_init(&options);
  EXPECT_EQ(options.mermaid_backend, MDHTML_MERMAID_AUTO);

  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  ASSERT_NE(pipeline, nullptr);

  // Mermaid rendering itself is covered by the core tests; here only the
  // option plumbing matters, so keep mermaid disabled and feed a value no
  // build knows about — it must map to auto without failing.
  options.mermaid_enabled = 0;
  options.mermaid_backend = 99;
  mdhtml_result* result = mdhtml_render(pipeline, "plain text\n", &options);
  ASSERT_NE(result, nullptr);
  ASSERT_EQ(mdhtml_result_ok(result), 1) << mdhtml_result_error(result);
  mdhtml_result_destroy(result);
  mdhtml_pipeline_destroy(pipeline);
}

TEST(MdhtmlCApiTest, FormulaBackendDefaultsToAutoAndToleratesUnknown) {
  mdhtml_render_options options;
  mdhtml_render_options_init(&options);
  EXPECT_EQ(options.formula_backend, MDHTML_FORMULA_AUTO);

  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  ASSERT_NE(pipeline, nullptr);

  options.formula_enabled = 0;
  options.formula_backend = 99;
  mdhtml_result* result = mdhtml_render(pipeline, "plain text\n", &options);
  ASSERT_NE(result, nullptr);
  ASSERT_EQ(mdhtml_result_ok(result), 1) << mdhtml_result_error(result);
  mdhtml_result_destroy(result);
  mdhtml_pipeline_destroy(pipeline);
}

TEST(MdhtmlCApiTest, CustomMetricsCallbacksAreUsed) {
  MetricCounters counters;
  mdhtml_font_metrics metrics;
  mdhtml_font_metrics_init(&metrics);
  metrics.user_data = &counters;
  metrics.resolve_family = &ResolveFamilyCallback;
  metrics.measure_text = &MeasureCallback;
  metrics.fingerprint = &FingerprintCallback;

  mdhtml_pipeline* pipeline = mdhtml_pipeline_create_with_metrics(&metrics);
  ASSERT_NE(pipeline, nullptr);
  mdhtml_render_options options;
  mdhtml_render_options_init(&options);
  mdhtml_result* result = mdhtml_render(
      pipeline, "```mermaid\ngraph TD; A[Hello]-->B[World];\n```\n", &options);
  ASSERT_NE(result, nullptr);
  ASSERT_EQ(mdhtml_result_ok(result), 1) << mdhtml_result_error(result);
  EXPECT_GT(counters.resolve.load(), 0);
  EXPECT_GT(counters.measure.load(), 0);

  mdhtml_result_destroy(result);
  mdhtml_pipeline_destroy(pipeline);
}

TEST(MdhtmlCApiTest, NullInputsAreSafe) {
  EXPECT_EQ(mdhtml_render(nullptr, "x", nullptr), nullptr);
  mdhtml_result_destroy(nullptr);
  mdhtml_pipeline_destroy(nullptr);
  mdhtml_pipeline_cancel_all(nullptr);
  mdhtml_job_destroy(nullptr);
  mdhtml_job_cancel(nullptr);
  EXPECT_EQ(mdhtml_job_wait(nullptr), nullptr);
  EXPECT_EQ(mdhtml_job_is_finished(nullptr), 1);
  EXPECT_EQ(mdhtml_result_ok(nullptr), 0);
  EXPECT_STREQ(mdhtml_result_html(nullptr), "");
  EXPECT_EQ(mdhtml_result_asset_count(nullptr), 0u);
  EXPECT_EQ(mdhtml_result_outline_count(nullptr), 0u);

  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  ASSERT_NE(pipeline, nullptr);
  mdhtml_result* result = mdhtml_render(pipeline, nullptr, nullptr);
  ASSERT_NE(result, nullptr);
  EXPECT_EQ(mdhtml_result_ok(result), 1);
  mdhtml_result_destroy(result);
  mdhtml_pipeline_destroy(pipeline);
}

TEST(MdhtmlCApiTest, ServiceStatusAndFingerprintAreAvailable) {
  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  ASSERT_NE(pipeline, nullptr);

  mdhtml_render_options options;
  mdhtml_render_options_init(&options);
  mdhtml_result* result = mdhtml_render(
      pipeline, "```cpp\nint x = 1;\n```\n\nInline $x^2$.\n", &options);
  ASSERT_NE(result, nullptr);
  ASSERT_EQ(mdhtml_result_ok(result), 1) << mdhtml_result_error(result);
  mdhtml_result_destroy(result);

  mdhtml_service_status status;
  std::memset(&status, 0, sizeof(status));
  mdhtml_service_status_init(&status);
  EXPECT_EQ(status.struct_size, sizeof(status));
  EXPECT_EQ(status.highlight.struct_size, sizeof(mdhtml_lane_status));
  EXPECT_EQ(mdhtml_pipeline_status(nullptr, &status), 0);
  EXPECT_EQ(mdhtml_pipeline_status(pipeline, nullptr), 0);
  ASSERT_EQ(mdhtml_pipeline_status(pipeline, &status), 1);
  for (int attempt = 0; attempt < 100 && (status.running_tasks != 0 ||
                                          status.highlight.loaded != 1);
       ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    ASSERT_EQ(mdhtml_pipeline_status(pipeline, &status), 1);
  }
  EXPECT_EQ(status.active_jobs, 0);
  EXPECT_EQ(status.queued_tasks, 0);
  EXPECT_EQ(status.running_tasks, 0);
  EXPECT_GT(status.highlight.workers, 0);
  EXPECT_EQ(status.highlight.alive + status.highlight.failed,
            status.highlight.workers);
  EXPECT_EQ(status.highlight.loaded, 1);
  EXPECT_GE(status.highlight.first_load_ms, 0);
  EXPECT_GE(status.highlight.js_memory_bytes, 0);
  EXPECT_GT(status.formula.workers, 0);
  EXPECT_GT(status.mermaid.workers, 0);

  const char* fingerprint = mdhtml_build_fingerprint();
  ASSERT_NE(fingerprint, nullptr);
  EXPECT_NE(std::strlen(fingerprint), 0u);
  EXPECT_STREQ(fingerprint, mdhtml_build_fingerprint());

  static_assert(MDHTML_BLOCK_HEADING == 1, "block kind contract");
  static_assert(MDHTML_ASSET_MERMAID == 1, "asset kind contract");
  static_assert(MDHTML_ADMONITION_KIND_QUESTION == 9,
                "admonition kind contract");
  static_assert(MDHTML_MERMAID_KIND_TIMELINE == 11, "mermaid kind contract");
  static_assert(MDHTML_INLINE_FOOTNOTE == (1u << 11), "inline flag contract");

  mdhtml_pipeline_destroy(pipeline);
}

}  // namespace
