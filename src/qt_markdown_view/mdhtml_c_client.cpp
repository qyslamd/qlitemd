#include "mdhtml_c_client.h"

#include <memory>
#include <utility>

#include "qt_md_font_metrics.h"

namespace {

QString CString(const char* value) {
  return value != nullptr ? QString::fromUtf8(value) : QString();
}

MdViewCoreResult ConvertResult(mdhtml_result* raw) {
  MdViewCoreResult result;
  if (raw == nullptr) {
    result.error = QStringLiteral("render failed");
    return result;
  }
  result.ok = mdhtml_result_ok(raw) == 1;
  result.cancelled = mdhtml_result_cancelled(raw) == 1;
  result.error = CString(mdhtml_result_error(raw));
  result.html = CString(mdhtml_result_html(raw));

  mdhtml_stats stats{};
  stats.struct_size = sizeof(stats);
  if (mdhtml_result_stats(raw, &stats) == 1) {
    result.stats.source_chars = stats.source_chars;
    result.stats.html_chars = stats.html_chars;
    result.stats.headings = stats.headings;
    result.stats.code_blocks = stats.code_blocks;
    result.stats.formulas = stats.formulas;
    result.stats.mermaid_blocks = stats.mermaid_blocks;
    result.stats.asset_count = stats.asset_count;
    result.stats.worker_tasks = stats.worker_tasks;
    result.stats.worker_failures = stats.worker_failures;
    result.stats.blocks = stats.blocks;
    result.stats.parse_ms = stats.parse_ms;
    result.stats.collect_ms = stats.collect_ms;
    result.stats.worker_ms = stats.worker_ms;
    result.stats.assemble_ms = stats.assemble_ms;
  }

  const size_t asset_count = mdhtml_result_asset_count(raw);
  result.assets.reserve(static_cast<int>(asset_count));
  for (size_t i = 0; i < asset_count; ++i) {
    MdViewCoreAsset asset;
    asset.id = CString(mdhtml_result_asset_id(raw, i));
    asset.formula = mdhtml_result_asset_kind(raw, i) == MDHTML_ASSET_FORMULA;
    asset.source = CString(mdhtml_result_asset_source(raw, i));
    asset.svg = CString(mdhtml_result_asset_svg(raw, i));
    asset.width = mdhtml_result_asset_width(raw, i);
    asset.height = mdhtml_result_asset_height(raw, i);
    asset.display = mdhtml_result_asset_display(raw, i) != 0;
    result.assets.append(std::move(asset));
  }

  const size_t code_count = mdhtml_result_code_block_count(raw);
  result.code_blocks.reserve(static_cast<int>(code_count));
  for (size_t i = 0; i < code_count; ++i) {
    MdViewCoreCodeBlock block;
    block.id = CString(mdhtml_result_code_block_id(raw, i));
    block.language = CString(mdhtml_result_code_block_language(raw, i));
    block.code = CString(mdhtml_result_code_block_code(raw, i));
    result.code_blocks.append(std::move(block));
  }

  const size_t heading_count = mdhtml_result_outline_count(raw);
  result.outline.reserve(static_cast<int>(heading_count));
  for (size_t i = 0; i < heading_count; ++i) {
    MdViewCoreHeading heading;
    heading.level = mdhtml_result_outline_level(raw, i);
    heading.text = CString(mdhtml_result_outline_text(raw, i));
    heading.anchor = CString(mdhtml_result_outline_anchor(raw, i));
    heading.id = CString(mdhtml_result_outline_id(raw, i));
    result.outline.append(std::move(heading));
  }

  const size_t block_count = mdhtml_result_block_count(raw);
  result.document_blocks.reserve(static_cast<int>(block_count));
  for (size_t i = 0; i < block_count; ++i) {
    MdViewCoreBlock block;
    block.kind = mdhtml_result_block_kind(raw, i);
    block.ordinal = mdhtml_result_block_ordinal(raw, i);
    block.parent = mdhtml_result_block_parent(raw, i);
    block.section = mdhtml_result_block_section(raw, i);
    block.level = mdhtml_result_block_level(raw, i);
    block.admonition = mdhtml_result_block_admonition(raw, i);
    block.mermaid_kind = mdhtml_result_block_mermaid_kind(raw, i);
    block.inline_flags = mdhtml_result_block_inline_flags(raw, i);
    block.children = mdhtml_result_block_children(raw, i);
    block.language = CString(mdhtml_result_block_language(raw, i));
    result.document_blocks.append(std::move(block));
  }
  return result;
}

}  // namespace

MdHtmlJobHandle::MdHtmlJobHandle(mdhtml_job* job) : job_(job) {}

MdHtmlJobHandle::~MdHtmlJobHandle() {
  mdhtml_job* job = job_.exchange(nullptr);
  if (job != nullptr) {
    mdhtml_job_destroy(job);
  }
}

void MdHtmlJobHandle::Cancel() {
  mdhtml_job* job = job_.load(std::memory_order_relaxed);
  if (job != nullptr) {
    mdhtml_job_cancel(job);
  }
}

MdViewCoreResult MdHtmlJobHandle::Wait() {
  mdhtml_job* job = job_.exchange(nullptr);
  if (job == nullptr) {
    return {};
  }
  mdhtml_result* raw = mdhtml_job_wait(job);
  MdViewCoreResult result = ConvertResult(raw);
  if (raw != nullptr) {
    mdhtml_result_destroy(raw);
  }
  mdhtml_job_destroy(job);
  return result;
}

mdhtml_pipeline* SharedMdHtmlPipeline() {
  static mdhtml_pipeline* pipeline = [] {
    // The metrics object and its callback user_data must outlive the
    // process-wide pipeline; intentionally kept for the process lifetime.
    auto* metrics = new QtMdFontMetrics();
    mdhtml_font_metrics c_metrics;
    FillQtMdFontMetrics(metrics, &c_metrics);
    return mdhtml_pipeline_create_with_metrics(&c_metrics);
  }();
  return pipeline;
}

QString MdHtmlBuildFingerprint() {
  static const QString fingerprint = CString(mdhtml_build_fingerprint());
  return fingerprint;
}
