#ifndef FILE_MARKDOWN_MDHTML_C_CLIENT_H_
#define FILE_MARKDOWN_MDHTML_C_CLIENT_H_

#include <atomic>

#include <QString>
#include <QVector>

#include "mdhtml_c.h"

struct MdViewCoreResult;

// Qt-side ownership of one C ABI render job. The worker thread calls Wait()
// once; Cancel() only calls mdhtml_job_cancel and is safe while Wait blocks.
class MdHtmlJobHandle {
 public:
  explicit MdHtmlJobHandle(mdhtml_job* job);
  ~MdHtmlJobHandle();
  MdHtmlJobHandle(const MdHtmlJobHandle&) = delete;
  MdHtmlJobHandle& operator=(const MdHtmlJobHandle&) = delete;

  void Cancel();

  // C ABI result converted into owned Qt data; the underlying C result and
  // job handles are destroyed before returning.
  MdViewCoreResult Wait();

 private:
  std::atomic<mdhtml_job*> job_{nullptr};
};

struct MdViewCoreAsset {
  QString id;
  bool formula = true;
  QString source;
  QString svg;
  int width = 0;
  int height = 0;
  bool display = false;
};

struct MdViewCoreCodeBlock {
  QString id;
  QString language;
  QString code;
};

struct MdViewCoreHeading {
  int level = 0;
  QString text;
  QString anchor;
  QString id;
};

struct MdViewCoreBlock {
  int kind = 0;
  int ordinal = 0;
  int parent = -1;
  int section = -1;
  int level = 0;
  int admonition = 0;
  int mermaid_kind = 0;
  uint32_t inline_flags = 0;
  int children = 0;
  QString language;
};

struct MdViewCoreStats {
  int source_chars = 0;
  int html_chars = 0;
  int headings = 0;
  int code_blocks = 0;
  int formulas = 0;
  int mermaid_blocks = 0;
  int asset_count = 0;
  int worker_tasks = 0;
  int worker_failures = 0;
  int blocks = 0;
  int64_t parse_ms = 0;
  int64_t collect_ms = 0;
  int64_t worker_ms = 0;
  int64_t assemble_ms = 0;
};

struct MdViewCoreResult {
  bool ok = false;
  bool cancelled = false;
  QString error;
  QString html;
  QVector<MdViewCoreAsset> assets;
  QVector<MdViewCoreCodeBlock> code_blocks;
  QVector<MdViewCoreHeading> outline;
  QVector<MdViewCoreBlock> document_blocks;
  MdViewCoreStats stats;
};

// Process-wide shared pipeline used by every QtMarkdownView. Created lazily on
// the GUI thread and intentionally kept for the process lifetime.
mdhtml_pipeline* SharedMdHtmlPipeline();

// Stable fingerprint of the core library, JS payloads and native backends.
QString MdHtmlBuildFingerprint();

#endif  // FILE_MARKDOWN_MDHTML_C_CLIENT_H_
