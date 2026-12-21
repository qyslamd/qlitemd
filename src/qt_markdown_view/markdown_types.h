#ifndef FILE_MARKDOWN_MARKDOWN_TYPES_H_
#define FILE_MARKDOWN_MARKDOWN_TYPES_H_

#include <functional>

#include <QByteArray>
#include <QImage>
#include <QString>

// worker 的渲染产物。image 是 2x 超采样位图；layout_* 是 1x 摆放尺寸
// （来自 SVG viewBox / ex 换算），与 image.width/height 刻意不同。
// png_bytes 与 image 同源：磁盘/内存缓存与导出直接用，避免重新编码。
// 只在 worker→GUI 的结果通道里存在，落地即拆成 CachedImage/PinnedImage
struct RenderedImage {
  QImage image;
  QByteArray png_bytes;
  int layout_width = 0;
  int layout_height = 0;
  bool isNull() const {
    return image.isNull() || png_bytes.isEmpty() || layout_width < 1 ||
           layout_height < 1;
  }
};

// 渲染产物的驻留形态（内存缓存/磁盘缓存）：只留 PNG 与摆放尺寸，
// 位图按需 QImage::fromData 重建——位图是 PNG 的数倍，驻留它会把
// 缓存内存放大数倍
struct CachedImage {
  QByteArray png_bytes;
  int layout_width = 0;
  int layout_height = 0;
  bool isNull() const {
    return png_bytes.isEmpty() || layout_width < 1 || layout_height < 1;
  }
};

// 大纲条目：level 是 1..6，text 是去掉内联标签后的纯文本，anchor 是最终
// slug（重名标题带 -1/-2 后缀），可直接传给 QtMarkdownView::ScrollToAnchor()
struct MarkdownHeading {
  int level = 0;
  QString text;
  QString anchor;
};

// Mirror of the core MdBlock model. Values match md_types.h and must stay in
// sync; qt_markdown_view.cpp asserts the mapping at compile time.
enum class MarkdownBlockKind : quint8 {
  kParagraph = 0,
  kHeading = 1,
  kBlockQuote = 2,
  kList = 3,
  kListItem = 4,
  kTaskItem = 5,
  kCodeBlock = 6,
  kMathBlock = 7,
  kMermaid = 8,
  kTable = 9,
  kImage = 10,
  kHtmlBlock = 11,
  kAdmonition = 12,
  kFootnoteDef = 13,
  kThematicBreak = 14,
  kOther = 15,
};

enum class MarkdownAdmonitionKind : quint8 {
  kNone = 0,
  kNote = 1,
  kInfo = 2,
  kTip = 3,
  kImportant = 4,
  kWarning = 5,
  kCaution = 6,
  kDanger = 7,
  kSuccess = 8,
  kQuestion = 9,
};

enum class MarkdownMermaidDiagram : quint8 {
  kUnknown = 0,
  kFlowchart = 1,
  kSequence = 2,
  kClass = 3,
  kState = 4,
  kEr = 5,
  kGantt = 6,
  kPie = 7,
  kJourney = 8,
  kGitGraph = 9,
  kMindmap = 10,
  kTimeline = 11,
};

struct MarkdownBlock {
  MarkdownBlockKind kind = MarkdownBlockKind::kOther;
  int ordinal = 0;
  int parent = -1;
  int section = -1;
  int level = 0;
  MarkdownAdmonitionKind admonition = MarkdownAdmonitionKind::kNone;
  MarkdownMermaidDiagram mermaid_kind = MarkdownMermaidDiagram::kUnknown;
  quint32 inline_flags = 0;
  int children = 0;
  QString language;
};

// 会改变 HTML 结构的渲染选项。渲染开关（公式/Mermaid）不在这里：纯函数
// 通过"传不传 sink"表达，视图层再翻译成这几个字段
enum class MarkdownAdmonitionMode {
  kGithub = 0,
  kMpe = 1,
};

// Mermaid 引擎的运行时选择。请求了本构建没有编译进的后端时，核心会退化到
// 另一个；kAuto 由核心逐图决定（merman 优先，失败回退 mermaid.js）。
enum class MarkdownMermaidBackend {
  kAuto = 0,
  kNative = 1,
  kQuickjs = 2,
};

// 公式引擎的运行时选择。RaTeX 为原生后端，QuickJS 跑 MathJax。
enum class MarkdownFormulaBackend {
  kAuto = 0,
  kNative = 1,
  kQuickjs = 2,
};

// SVG 光栅化后端的运行时选择。QtSvg 对当前公式/Mermaid SVG 支持不完整，
// 因此默认使用 resvg；需要兼容旧行为时可由用户切换到 QtSvg。
enum class MarkdownSvgBackend {
  kResvg = 0,
  kQtSvg = 1,
};

// True when the SVG backend is compiled in and usable in this build.
bool IsSvgBackendAvailable(MarkdownSvgBackend backend);

struct MarkdownRenderOptions {
  bool code_line_numbers = false;
  MarkdownAdmonitionMode admonition_mode = MarkdownAdmonitionMode::kMpe;
  MarkdownMermaidBackend mermaid_backend = MarkdownMermaidBackend::kAuto;
  MarkdownFormulaBackend formula_backend = MarkdownFormulaBackend::kAuto;
  std::function<void(const MarkdownHeading&)> outline;
  std::function<QString(const QString& code, const QString& language)>
      highlight;
};

enum class MarkdownTheme {
  Light,
  Dark,
};

// 诊断开关：trace 打开后按阶段打日志；dump_directory 非空时落中间产物。
// 二者默认关闭，计数始终存在（几个整数自增）
struct MarkdownDiagnostics {
  bool trace = false;
  QString dump_directory;
};

// worker 回传的中间产物；由 GUI 统一分配序号并落盘
struct MarkdownRenderArtifact {
  QString name;
  QByteArray bytes;
};

// 引擎状态：每个引擎一份（同步入口线程局部，异步 worker 各自持有）
struct MarkdownEngineStatus {
  bool loaded = false;
  bool permanently_failed = false;
  qint64 first_load_ms = 0;
};

// 上下文状态：视图级计数
struct MarkdownContextStatus {
  quint64 renders = 0;
  quint64 failures = 0;
  quint64 memory_cache_hits = 0;
  quint64 memory_cache_misses = 0;
  quint64 disk_cache_hits = 0;
  quint64 disk_cache_misses = 0;
  quint64 image_cache_hits = 0;
  quint64 image_cache_misses = 0;
};

struct MarkdownRendererStatus {
  MarkdownEngineStatus highlighter;
  MarkdownEngineStatus formula;
  MarkdownEngineStatus mermaid;
  MarkdownContextStatus highlight_context;
  MarkdownContextStatus formula_context;
  MarkdownContextStatus mermaid_context;
  MarkdownContextStatus image_context;
};

// 共享 worker 池的实时状态；queued = 还没取出的任务，processing = 正在算的
struct MarkdownPoolStatus {
  QString name;
  int workers = 0;
  int alive = 0;
  int failed = 0;
  int queued = 0;
  int processing = 0;
  qint64 js_memory_bytes = 0;
};

struct MarkdownServiceStatus {
  MarkdownPoolStatus highlight;
  MarkdownPoolStatus formula;
  MarkdownPoolStatus mermaid;
  int pending_batches = 0;
  int pending_tasks = 0;
};

// 内存缓存实际占用（QString 按 UTF-16 字符估算，pixmap 用 QCache cost）
struct MarkdownCacheUsage {
  int highlight_entries = 0;
  qint64 highlight_bytes = 0;
  int formula_entries = 0;
  qint64 formula_bytes = 0;
  int mermaid_entries = 0;
  qint64 mermaid_bytes = 0;
  int pixmap_entries = 0;
  qint64 pixmap_bytes = 0;
  qint64 pixmap_limit_bytes = 0;
};

struct MarkdownDocumentStats {
  int source_chars = 0;
  int html_chars = 0;
  int headings = 0;
  int code_blocks = 0;
  int formulas = 0;
  int mermaid_blocks = 0;
};

struct MarkdownRenderTimings {
  qint64 parse_ms = 0;
  qint64 collect_ms = 0;
  qint64 worker_ms = 0;
  qint64 worker_max_ms = 0;
  qint64 assemble_ms = 0;
  qint64 layout_ms = 0;
  qint64 total_ms = 0;
};

struct MarkdownRenderHistory {
  quint64 requests_started = 0;
  quint64 requests_finished = 0;
  quint64 requests_cancelled = 0;
  quint64 stale_results = 0;
  quint64 failed_worker_results = 0;
};

// 上下文配置：缓存目录、容量、诊断。默认值即 QtMarkdownView 的默认行为
struct MarkdownRenderContextOptions {
  bool persistent_cache_enabled = true;
  // 空 = QStandardPaths::CacheLocation + "/markdown-render"；
  // 非空 = 直接作为本模块的缓存根目录
  QString cache_directory;
  qint64 image_cache_bytes = 64LL * 1024 * 1024;
  // 条目上限同时约束内存与磁盘；字节上限只约束磁盘
  int highlight_cache_entries = 512;
  int formula_cache_entries = 512;
  int mermaid_cache_entries = 64;
  qint64 formula_cache_bytes = 16LL * 1024 * 1024;
  qint64 mermaid_cache_bytes = 128LL * 1024 * 1024;
  MarkdownDiagnostics diagnostics;
};

#endif  // FILE_MARKDOWN_MARKDOWN_TYPES_H_
