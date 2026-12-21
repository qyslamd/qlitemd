#include <cstdio>
#include <cstring>

#include "mdhtml_c.h"

#if defined(QLITEMD_SDK_CONSUMER_HAS_RESVG)
#include "resvg.h"
#endif

int main() {
  const char* fingerprint = mdhtml_build_fingerprint();
  if (fingerprint == nullptr || fingerprint[0] == '\0') {
    std::fprintf(stderr, "missing build fingerprint\n");
    return 1;
  }
  mdhtml_pipeline* pipeline = mdhtml_pipeline_create();
  if (pipeline == nullptr) {
    std::fprintf(stderr, "failed to create pipeline\n");
    return 1;
  }
  mdhtml_render_options options;
  mdhtml_render_options_init(&options);
  const char* markdown =
      "# SDK consumer\n\n"
      "```cpp\n"
      "int answer = 42;\n"
      "```\n";
  mdhtml_result* result = mdhtml_render(pipeline, markdown, &options);
  const bool ok = result != nullptr && mdhtml_result_ok(result) == 1;
  if (!ok) {
    std::fprintf(
        stderr, "render failed: %s\n",
        result != nullptr ? mdhtml_result_error(result) : "null result");
  }
  if (result != nullptr) {
    const char* html = mdhtml_result_html(result);
    if (html == nullptr || std::strstr(html, "SDK consumer") == nullptr) {
      std::fprintf(stderr, "rendered HTML is missing heading text\n");
      mdhtml_result_destroy(result);
      mdhtml_pipeline_destroy(pipeline);
      return 1;
    }
    mdhtml_result_destroy(result);
  }

  mdhtml_service_status status;
  mdhtml_service_status_init(&status);
  if (mdhtml_pipeline_status(pipeline, &status) != 1 ||
      status.highlight.workers <= 0) {
    std::fprintf(stderr, "pipeline status is invalid\n");
    mdhtml_pipeline_destroy(pipeline);
    return 1;
  }
  mdhtml_pipeline_destroy(pipeline);
  if (!ok) {
    return 1;
  }

#if defined(QLITEMD_SDK_CONSUMER_HAS_RESVG)
  resvg_options* resvg = resvg_options_create();
  if (resvg == nullptr) {
    std::fprintf(stderr, "failed to create resvg options\n");
    return 1;
  }
  resvg_options_destroy(resvg);
#endif
  std::printf("qlitemd sdk consumer ok: %s\n", fingerprint);
  return 0;
}
