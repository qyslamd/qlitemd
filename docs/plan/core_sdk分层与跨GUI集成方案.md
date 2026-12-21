# core_sdk 分层与跨 GUI 集成方案

## 1. 结论

采用按 GUI 框架逐层拆解的结构：

```text
qlitemd core_sdk（预编译、平台相关、零 Qt）
        │
        ├── Qt 渲染层（litehtml + qlitehtml + 可选 resvg/QtSvg）
        │       └── qt_markdown_view（纯 Qt 控件封装）
        │               └── qt_md_viewer（Qt 应用外壳）
        │
        ├── GPUI 渲染层（litehtml 绘制桥 + core_sdk FFI）
        │       └── apps/gpui_md_viewer
        │
        └── Avalonia 渲染层（LiteHtmlSharp.Avalonia + core_sdk P/Invoke）
                └── apps/avalonia_md_viewer
```

已确定的边界：

1. **core_sdk 的对外契约只有 C ABI `qlitemd_mdhtml_c`**。
   `qlitemd::mdhtml` C++ 静态库只保留在 qlitemd 仓库内部，用于构建
   `qlitemd_mdhtml_c` 和内部测试；**不再安装、不再随 core SDK 发布、不再
   作为消费接口**。C++ 宿主如果需要静态库，应从 core 源码包自行构建。
2. **core_sdk 自己负责链接闭包和运行时闭包**：消费方只链接
   `qlitemd::mdhtml_c`，不再单独链接 md4c、QuickJS、RaTeX、merman。
   运行时所需的 `ratex_ffi`、`merman_ffi` 由 core SDK 统一声明和部署。
3. **resvg 纳入 core_sdk 的公开可选组件，同时是真正的编译期可选**：
   - core 本身不链接 resvg；core SDK 在平台有预编译库时发布 resvg 头文件、
     库、CMake target 和许可证；
   - Qt `qt_markdown_view` 使用 `QLITEMD_QT_ENABLE_RESVG` 控制是否链接
     resvg；没有 resvg 库或消费方关闭该选项时，源码不 include `resvg.h`、
     不链接 resvg，默认降级到 QtSvg；
   - QtSvg 和 Skia 对 Mermaid/LaTeX 生成的 SVG 支持不稳定，存在 resvg 时
     仍以 resvg 为首选默认后端。
4. **主题与渲染资源由渲染层/应用自己维护**，不属于 core_sdk。不同 GUI
   框架、不同应用可以有自己的皮肤、主题 CSS 和 litehtml 基础样式，不做
   跨 GUI 的强制共享主题源。
5. **qlitehtml/litehtml/md4c 采用“保留上游源码归档、解压后按序打补丁”的
   方式**，参考 `qwidget-new-ui` 的依赖管理。源码归档与补丁文件都保存在包
   内，配置阶段解压并应用补丁，补丁清晰可审计；接受归档体积成本。
6. **examples 目录取消**：Avalonia 验证程序移到 `apps/avalonia_md_viewer`；
   `examples/qt_widget_minimal` 和 `examples/minimal` 删除，不再作为独立
   示例包维护。替代验证放到 `tests/`（见 §6.4）。
7. **产物收敛**：
   - core SDK 统一为一个多平台 `tar.gz`；
   - 源码包按层级分为 core、qt-markdown-view、full 三层 `tar.gz`；
   - GPUI 和 Avalonia 不单独发布源码包，只随完整源码包提供；
   - `qt_md_viewer` 继续保留 Windows 安装包和 PDB 产物。
8. **原 `src/markdown_view/` 目录更名为 `src/qt_markdown_view/`**，在路径
   上标明 Qt 专用子包，与零 Qt 的 `src/mdhtml/` 区分。公开 API 类名改为
   `QtMarkdownView`，CMake target 改为 `qlitemd::qt_markdown_view`；不保留
   旧类名和旧 target 别名，旧调用点在迁移时同步更新。

多 GUI 接入的价值在于用不同语言、不同窗口框架反复验证 core_sdk 的 C ABI
和渲染契约，而不是维护多套核心实现。

---

## 2. 三层职责划分

### 2.1 core_sdk

**定位**：预编译、平台相关、零 Qt 的 Markdown 渲染核心。

**核心组件**：

- `qlitemd_mdhtml_c` 动态库（Windows DLL + 导入库，Linux SO）；
- 公开 C ABI 头文件：`include/qlitemd/mdhtml_c.h`；
- 内部实现闭包：md4c、QuickJS、mdhtml、highlight.js/MathJax/mermaid.js
  字节码；
- 运行时依赖：RaTeX、merman 的 DLL/SO；
- 许可证、版本信息和 CMake 包配置 `qlitemdConfig.cmake`。

**公开可选组件（resvg）**：

- `include/qlitemd/resvg.h`；
- 对应平台的 `resvg.dll`/`resvg.dll.lib` 或 `libresvg.so`；
- CMake target `qlitemd::resvg`（文件存在时定义）；
- resvg 的许可证和版本说明；
- 文档明确：core_sdk **不链接** resvg，只有渲染层选择 resvg 光栅化 SVG
  时才使用这个组件。

**不包含**：

- `qlitemd::mdhtml` 静态库、`md4c`/`qjs` 静态库及其 C++ 公开头文件；
- Qt、litehtml、qlitehtml；
- `qt_markdown_view` 的源码、主题 CSS、图片 token/缓存逻辑；
- qlitehtml/litehtml/md4c 源码树和补丁；
- 渲染层自己的主题和 UI 资源。

**稳定接口**：

- `mdhtml_c.h` 的 C ABI、`MDHTML_ABI_VERSION`、`struct_size` 版本化结构；
- 异步任务、取消、进度回调、字体度量回调；
- HTML、资产、大纲、代码块、结构化 blocks、front matter、统计信息；
- 服务/引擎状态和缓存指纹（本次补齐，见 §4.1）。

### 2.2 Qt 渲染层（在 qt_markdown_view 子包内）

**定位**：把 core_sdk 产出的 HTML 和 SVG 资产变成 Qt 可显示的界面。

**职责**：

- 引入 litehtml + qlitehtml，管理上游源码归档、解压和补丁应用；
- 把 core 返回的 `qlitemd-asset:<id>` 替换成图片 token / data URI；
- SVG 光栅化：存在 resvg 时优先使用；编译期未启用或库缺失时降级到
  QtSvg；QtSvg 前的 Mermaid 兼容清理属于本层；
- 将 Qt 字体度量桥接为 `mdhtml_c` 的字体回调；
- 主题 CSS 与 Qt 资源（`light.css`、`dark.css` 等）；
- 资源安全校验、PNG 持久缓存、QImage/QPixmap 生命周期；
- 提供 QLiteHtmlWidget 容器、选择、查找、缩放、打印、导出 HTML/PDF 等
  能力。

**不职责**：

- Markdown 解析、代码高亮、公式/Mermaid 生成；
- 编译 QuickJS、md4c、`qjsc`、JS 载荷；
- 直接调用 `MdHtmlPipeline` 等 core C++ 内部对象。

### 2.3 qt_markdown_view 子包

**定位**：qlitemd 仓库中的独立 Qt 子包，对外暴露 `QtMarkdownView` 控件。

**形态**：

- 目录为 `src/qt_markdown_view/`；
- 有自己的 CMake 入口，可作为独立子包配置和构建；
- 独立模式通过 `find_package(qlitemd CONFIG REQUIRED)` 获取
  `qlitemd::mdhtml_c`，并用 `if(TARGET qlitemd::resvg)` 判断可选 resvg；
- 顶层 qlitemd 开发构建可以通过本地 core 目标带入，但两种模式必须使用
  同一套 C ABI，不能依赖 core 内部头文件；
- 依赖 Qt Widgets/Gui/Svg/PrintSupport、core_sdk C ABI、本层的
  litehtml/qlitehtml 和可选 resvg。

**“纯 Qt”的准确含义**：

- 它是 Qt 封装层，不再包含重复的 Markdown/高亮/公式/Mermaid 实现；
- 构建规则中不再有 `qjsc`、QuickJS 字节码生成、md4c 源文件或 JS 载荷；
- 仍然依赖 core_sdk 的 C ABI，依赖链是
  `qt_markdown_view -> core_sdk`，不是“零依赖”。

### 2.4 qt_md_viewer

**定位**：Qt 产品外壳。

- 负责侧栏、文档树、书签、设置、标签页、主题、会话恢复、搜索 UI 等；
- 只依赖 `QtMarkdownView` 的公开 API；
- 不直接调用 core_sdk，也不包含渲染实现细节。

### 2.5 非 Qt GUI 适配层

**GPUI（`apps/gpui_md_viewer`）**：

```text
Markdown -> qlitemd_mdhtml_c (FFI)
         -> HTML + SVG 资产
         -> native/bridge.cpp (litehtml document_container -> C ABI)
         -> GPUI canvas (paint_quad / shape_line / paint_image)
```

**Avalonia（`apps/avalonia_md_viewer`，从 examples 迁入）**：

```text
Markdown -> qlitemd_mdhtml_c (P/Invoke)
         -> HTML + SVG 资产
         -> LiteHtmlSharp.Avalonia
         -> Svg.Skia 或 core SDK 可选 resvg 光栅化 SVG
```

这两个应用只消费 core_sdk 的 C ABI，不依赖 Qt、`QtMarkdownView` 或 Qt
渲染层的任何代码。GPUI 和 Avalonia 不属于单独发布的源码包，只随完整
源码包提供。

---

## 3. 对当前思路的逐条评审

| 观点 | 判断 | 补充边界 |
| --- | --- | --- |
| core_sdk 预编译、平台相关、零 Qt | 正确 | 以 C ABI 动态库为唯一对外契约；不发布静态库和 C++ SDK 头文件 |
| Qt 渲染层直接使用 core_sdk | 正确 | 只链接 `qlitemd::mdhtml_c`，不单独链接 md4c/qjs/ratex/merman |
| 不再单独处理 core_sdk 链接过的库 | 正确 | core_sdk 包内声明运行时文件，消费方不重复处理 |
| resvg 纳入 core_sdk | 正确，作为公开可选组件且编译期可选 | core 不链接 resvg；Qt 子包没有 resvg 时编译期降级到 QtSvg；QtSvg/Skia 对复杂 SVG 不稳定，有 resvg 时优先 |
| 主题与渲染资源由渲染层维护 | 正确 | 每个 GUI/应用可以有自己的主题和 litehtml 基础样式，core_sdk 不捆绑皮肤 |
| Qt 层处理 litehtml 和 qlitehtml | 正确 | 源码归档保留，解压后按序应用 `patches/qlitehtml/`；随代码维护补丁 |
| markdown_view 是纯 Qt 控件封装 | 正确 | 纯 Qt 封装，不包含 core 实现；通过 C ABI 依赖 core_sdk，不依赖 C++ 静态库 |
| qt_md_viewer 在最后一层 | 正确 | 应用层不直接感知 core_sdk 内部结构 |
| GPUI/Avalonia 直接基于 core_sdk | 正确 | 用 FFI/P/Invoke 消费 C ABI；各自负责 litehtml 适配和 SVG 光栅化 |
| 多 GUI 框架验证 core_sdk 稳定性 | 正确且应固化为契约测试 | 用 `tests/` 和两个 app 验证 ABI、异步、字体回调和资产访问 |
| examples 不保留 | 正确 | Avalonia 迁入 `apps/`；`qt_widget_minimal`/`minimal` 删除；验证由 apps 与 tests 承担 |

---

## 4. 需要补强的 SDK 契约

### 4.1 C ABI 作为唯一跨语言契约

所有结构体继续使用 `struct_size` 追加字段，不能重排或改类型；新能力优先
加到 C ABI。`mdhtml_result_*` 返回的字符串归库所有，消费方必须在
`mdhtml_result_destroy` 前完成拷贝。回调线程和生命周期写入头文件与文档，
Qt/C#/Rust 适配层各自遵守。

#### 4.1.1 补齐服务/引擎状态接口

现有 C ABI 缺少 pipeline 和引擎状态，必须补齐，否则 `QtMarkdownView` 迁移
后无法实现公开的 `render_service_status()`、`renderer_status()` 和
`qt_md_viewer` 的 `RenderStatusPanel`。

建议新增（全部按 `struct_size` 版本化，只追加字段）：

```c
typedef struct mdhtml_lane_status {
  uint32_t struct_size;
  int workers;              /* 配置的 worker 数 */
  int alive;                /* 存活 worker 数 */
  int failed;               /* 失败/退出 worker 数 */
  int queued;               /* lane 队列中等待的任务数 */
  int processing;           /* 正在处理的任务数 */
  int loaded;               /* 该 lane 的引擎是否已加载 */
  int permanently_failed;   /* 引擎是否已失败且不再重试 */
  int64_t first_load_ms;    /* 该 lane 首次加载引擎耗时 */
  int64_t js_memory_bytes;  /* 该 lane QuickJS 堆内存合计，非 QuickJS 为 0 */
} mdhtml_lane_status;

typedef struct mdhtml_service_status {
  uint32_t struct_size;
  int active_jobs;          /* 进行中的渲染 job 数 */
  int queued_tasks;         /* 三个 lane 排队任务合计 */
  int running_tasks;        /* 三个 lane 正在处理任务合计 */
  mdhtml_lane_status highlight;
  mdhtml_lane_status formula;
  mdhtml_lane_status mermaid;
} mdhtml_service_status;

MDHTML_API int MDHTML_CALL
mdhtml_pipeline_status(const mdhtml_pipeline* pipeline,
                       mdhtml_service_status* status);
```

语义约定：

- `mdhtml_pipeline_status` 成功返回 1，参数为空返回 0；只写入
  `status->struct_size` 覆盖的字段。
- `mdhtml_lane_status` 的 `loaded`、`permanently_failed`、`first_load_ms`
  由 core 按 lane 聚合；`js_memory_bytes` 为 lane 内各 worker 的合计。
- `MdPipelineOptions` 的 worker 数/队列容量/worker 栈大小首版继续使用
  core 默认值（highlight 2、formula 2、mermaid 4、queue 256）；C ABI
  可以后续追加 `mdhtml_pipeline_create_with_options`，状态接口先报告实际
  生效的 worker 数。
- `markdown_view` 的 `render_service_status()` 直接由 C ABI 状态转换；
  `MarkdownRenderContext::status()` 不再调用将被删除的
  `HighlightEngineStatus()`、`FormulaEngineStatus()`、
  `MermaidEngineStatus()`，改为合并 C ABI 状态与 Qt 侧按视图维护的计数
  （renders/failures/cache hits 等）。`RenderStatusPanel` 无需降级。
- 为状态接口和字段级行为补充 `tests/mdhtml/mdhtml_c_test.cpp`，并更新
  GPUI Rust binding、Avalonia P/Invoke binding（即使暂时不展示状态，也
  应保持 ABI 声明同步）。

#### 4.1.2 补齐缓存指纹接口

Qt 子包删除 JS 字节码生成后，`render_cache.cpp` 不能再引用
`markdown_bytecode.h` 中的 `md_mj/md_mm/md_pb/md_ds` 数组。C ABI 应提供
稳定指纹，例如：

```c
/* 返回归库所有的 UTF-8 字符串；版本或内置 JS/原生后端变化时值会变化 */
MDHTML_API const char* MDHTML_CALL mdhtml_build_fingerprint(void);
```

指纹内容建议包括 `MDHTML_VERSION_STRING`、ABI 版本、内置 JS 载荷哈希、
RaTeX/merman 后端版本；Qt 持久缓存 key 使用该指纹并递增本地缓存格式
版本，使旧缓存自动失效。禁止在 Qt 子包中复制或引用 core 的字节码符号。

#### 4.1.3 现有接口迁移注意点

- `mdhtml_result_code_block_*` 暴露 `id`、`language`、`code`，没有
  `MdCodeBlock.index`；`markdown_view` 的 copy 表必须以
  `mdhtml_result_code_block_id()` 的字符串作为 key，不能继续用
  `QString::number(block.index)`。
- `mdhtml_result_block_parent()` / `mdhtml_result_block_section()` 对非法
  索引返回 0，而合法顶层值是 -1；调用方必须先判断
  `index < mdhtml_result_block_count()`，再解释返回值。
- 结果访问器已覆盖 HTML、资产（id/kind/source/svg/width/height/display）、
  大纲、code blocks、结构化 blocks、front matter、stats；`MdSvgProfile`
  不进 C ABI，QtSvg 清理继续留在 Qt 渲染层。

### 4.2 运行时闭包和部署

core SDK 的包内提供明确的运行时文件清单：

- Windows：`bin/qlitemd_mdhtml_c.dll`、`lib/qlitemd_mdhtml_c.lib`、
  `bin/ratex_ffi.dll`、`bin/merman_ffi.dll`；
- Linux：`lib/libqlitemd_mdhtml_c.so`、`lib/libratex_ffi.so`、
  `lib/libmerman_ffi.so`；
- 可选 resvg：`bin/resvg.dll` / `lib/resvg.dll.lib`，或
  `lib/libresvg.so`；
- 不再包含 `qlitemd_mdhtml.lib/.a`、`md4c.lib/.a`、`qjs.lib/.a` 以及
  `md_pipeline.h`/`md_types.h` 等 C++ 头文件。

CMake 侧：

- `qlitemd::mdhtml_c` 目标自带 include 路径、`MDHTML_SHARED` 定义和导入库
  信息；
- `qlitemdConfig.cmake` 中定义安装版 `qlitemd_copy_runtime(target)`：
  复制必需的 `ratex_ffi`、`merman_ffi`，并在 `qlitemd::resvg` 存在时按
  需复制 resvg 运行库；函数通过 POST_BUILD 复制到
  `$<TARGET_FILE_DIR:target>`，与现有 `add_subdirectory` 模式行为一致；
- Linux 侧给 `qlitemd_mdhtml_c` 设置安装期 `INSTALL_RPATH "$ORIGIN"`，使其
  能从同目录 `lib/` 找到 `libratex_ffi.so`/`libmerman_ffi.so`；同时提供
  `qlitemd_copy_runtime(target)` 供消费者把运行库复制到可执行文件目录。
  文档给出可验证命令（设置 `LD_LIBRARY_PATH` 或使用 helper 两种方式）；
- `qlitemd::mdhtml` 只作为仓库内部 CMake target，不 install、不 export、
  不出现在 `qlitemdConfig.cmake`；`qlitemd_mdhtml_c` 在内部直接链接它。
- `qlitemd::resvg` 在安装前缀内存在 resvg 文件时导出（见 §4.3）。

### 4.3 resvg 公开可选组件与编译期降级

core_sdk 中增加 resvg 可选组件，包括：

- 公开头文件安装到 `include/qlitemd/resvg.h`（来自
  `3rdparty/resvg/include/resvg.h`）；
- 各平台运行时库和导入库（Windows `bin/resvg.dll`、
  `lib/resvg.dll.lib`；Linux `lib/libresvg.so`）；
- 版本、许可证和平台支持说明；
- `qlitemdConfig.cmake` 中在对应文件存在时定义 `qlitemd::resvg` imported
  target，并设置 `QLITEMD_RESVG_AVAILABLE` 之类的变量供消费方判断；
- `package_core_sdk.py` 将 resvg 文件视为**可选**：存在则校验并打包，不存在
  时不使整个 SDK 失败；测试同时覆盖有/无 resvg 两种 stage。

`qt_markdown_view` 的 `svg_rasterizer` 与 CMake 必须真正支持编译期可选：

- 子包 CMake 提供 `QLITEMD_QT_ENABLE_RESVG`（默认 `ON`）：当
  `TARGET qlitemd::resvg` 存在且选项为 `ON` 时定义
  `QLITEMD_QT_HAS_RESVG=1` 并链接 `qlitemd::resvg`；target 不存在或选项为
  `OFF` 时只记录 STATUS，不报错、不链接 resvg；
- `svg_rasterizer.cpp` 用 `#if defined(QLITEMD_QT_HAS_RESVG) && QLITEMD_QT_HAS_RESVG`
  包住 `#include "resvg.h"` 和 resvg 实现；
- 未启用 resvg 时：
  - `QtMarkdownView` 默认 `svg_backend()` 为 `kQtSvg`；
  - `SetSvgBackend(kResvg)` 明确发出 `qWarning` 并降级到 `kQtSvg`，
    `svg_backend()` 返回实际生效值；
  - `settings_panel` 的 SVG 后端下拉框禁用或隐藏 resvg 选项；
- 启用 resvg 时默认仍为 `kResvg`，可运行时切换 QtSvg；QtSvg 前的
  Mermaid 兼容清理保留；
- 顶层 qlitemd CMake 不再因为缺少 resvg 预编库而 `FATAL_ERROR`（仅 core
  使用 resvg 无关），resvg target/install 条件化。

resvg 是 SDK 提供的可选能力，不是 `qlitemd_mdhtml_c` 的运行时链接依赖；
不使用 resvg 的宿主不应被迫部署它。

### 4.4 主题与渲染资源

- core_sdk 不包含主题 CSS、litehtml 基础样式或应用皮肤；
- 根 `resources/` 保留 core 所需的 JS 载荷（highlight/MathJax/Mermaid/
  dom shim/path bbox）和 JS 许可证；
- 主题 CSS `light.css`/`dark.css` 移到
  `src/qt_markdown_view/resources/themes/`，由 Qt 子包自己的
  `markdown_res.qrc` 引用；
- GPUI、Avalonia 各自维护自己的主题和 litehtml 基础样式（例如
  `apps/gpui_md_viewer` 和 `apps/avalonia_md_viewer` 各自的资源目录），
  不强制共享同一份主题源；
- 同步更新引用路径：`src/qt_markdown_view/markdown_res.qrc`、GPUI
  `rust/src/html.rs`、Avalonia 项目文件和 `apps/gpui_md_viewer` 相关路径。

### 4.5 qlitehtml/litehtml/md4c 源码归档与补丁

采用与 `qwidget-new-ui` 一致的“归档 + 解压 + 补丁”管理方式。源码来源：

- litehtml：`D:\software\aa-sources\litehtml-0.10.tar.gz`；
- md4c：`D:\software\aa-sources\md4c-0.6.0.zip`；
- qlitehtml：`D:\software\aa-sources\qlitehtml` 目录（当前为 git 工作树，
  含上游提交和本地调整）。交付前应打包为固定归档，例如
  `qlitehtml-<commit>.tar.gz`，并在包信息中记录 commit、归档 SHA256；
- 现有 `3rdparty/patches/qlitehtml/` 的补丁保留并迁入 Qt 子包的补丁目录；
  现有 `qlitehtml/src/CMakeLists.txt` 等“本仓改动”要重新整理成 patch 文件，
  不能继续在解压后的源码树里手工隐式修改；
- `3rdparty/litehtml`、`3rdparty/qlitehtml`、`3rdparty/md4c` 源码目录不再
  作为受版本控制的源码树存在；迁移前先与上述归档对比，把所有本地差异
  沉淀到对应补丁目录（md4c/litehtml 若与上游一致则无需补丁）。

建议布局（以 qwidget-new-ui 方式在源码树解压，解压目录 gitignored）：

```text
# qlitemd 仓库根/完整源码包
3rdparty/
├── md4c-0.6.0.zip                 core 依赖归档
├── litehtml-0.10.tar.gz           Qt/GPUI 共用的 litehtml 归档
├── qlitehtml-<commit>.tar.gz      Qt 子包依赖归档
├── patches/
│   ├── md4c/                      若有本地差异
│   ├── litehtml/                  若有本地差异
│   └── qlitehtml/                 0001-... 现有补丁集
├── md4c-0.6.0/                    配置阶段解压生成，git 忽略
├── litehtml-0.10/                 配置阶段解压生成，git 忽略
└── qlitehtml-<commit>/            配置阶段解压生成，git 忽略
```

Qt 独立子包 `qlitemd-<version>-qt-markdown-view-src.tar.gz` 内部自带
`third_party/` 副本（litehtml 归档、qlitehtml 归档、补丁、解压脚本），
不依赖仓库根的 `3rdparty/`；完整源码包使用仓库根 `3rdparty/` 作为单一
来源，避免 Qt 子包与 GPUI 各自维护不同 litehtml 版本。

构建流程建议：

1. `cmake/extract_dependencies.cmake`：检查归档存在，解压到归档同名目录
   （去掉单层顶层目录）；使用 `cmake -E tar xf`（支持 tar/tar.gz/zip），
   必要时按 qwidget-new-ui 优先 7z；已存在且 stamp 有效则跳过；支持
   `QLITEMD_THIRDPARTY_EXTRACT_ROOT` 将解压根覆盖到构建目录，以适应只读
   源码目录。
2. `cmake/patch_dependencies.cmake`：按文件名排序应用补丁，运行目录为
   解压后的库根目录（qlitehtml 用 qlitehtml 根目录）；命令为
   `git -c core.autocrlf=false apply --ignore-whitespace -p1`，并设置
   `GIT_CEILING_DIRECTORIES` 防 git 向上找到主仓 `.git`。
3. 每个补丁成功后写 `.patch_applied_<stem>` 标记；标记中记录归档 SHA256
   和补丁列表哈希，归档或补丁变化时自动重新解压/重放，避免复用旧源码树。
4. 配置阶段要求机器有 `git`（CI 已满足）；若消费环境没有 git，需提供
   预先解压并打过补丁的目录或显式报错说明。
5. 许可证安装从解压目录读取（或保留独立许可证文件），不依赖被删除的
   受控源码树路径。

补丁归属：md4c 补丁属于 core 源码包；qlitehtml/litehtml 补丁属于 Qt
子包。GPUI 在仓库内构建时使用仓库根的解压/补丁脚本；独立 Qt 源码包内
使用自己的 `third_party` 副本。

---

## 5. qt_markdown_view 独立子包改造清单

### 5.1 文件保留、迁移和删除

保留并改造为纯 Qt / C ABI：

- `markdown_view.*`、`markdown_theme.*`、`markdown_types.h`；
- `render_cache.*`、`render_diagnostics.*`、`markdown_render_context.*`；
- `svg_rasterizer.*`、`mermaid_svg_cleanup.*`、`html_escape.h`；
- `qt_md_font_metrics.*`（改为实现 `mdhtml_font_metrics` 回调并通过
  `mdhtml_pipeline_create_with_metrics` 传入）；
- `markdown_res.qrc` 和 `resources/themes/`。

新增 Qt 侧薄封装：

- `mdhtml_c_client.*`：RAII 封装 `mdhtml_pipeline*`、`mdhtml_job*`、
  `mdhtml_result*`，负责创建/销毁、进度回调、取消、等待和结果访问；
  注意 `mdhtml_job_destroy` 不能与 `mdhtml_job_wait` 并发调用，取消后必须
  在等待线程结束后销毁；
- `render_keys.*`：从待删除的旧渲染器迁出
  `FormulaRenderKey`、`MermaidRenderKey`、`MermaidRenderVariant`、
  `MermaidFontFamily` 等 token/缓存 key 辅助函数；
- 结果转换辅助：将 `MdAsset`/outline/blocks/code blocks 转为 Qt 结构，
  code block copy key 使用 `mdhtml_result_code_block_id()`。

删除或迁出（相关测试同步删除/迁移到 mdhtml 测试）：

- `markdown_to_html.*`、`code_highlighter.*`、`formula_renderer.*`、
  `mermaid_renderer.*`、`merman_renderer.*`、`js_runtime.*`、
  `markdown_engine_state.h`、`markdown_bytecode.h`、`render_service.*`、
  `markdown_render_tasks.*`、`heading_ids.h`（若不再被 Qt 侧使用）；
- `markdown_view.cpp` 中对上述头文件的 include 和旧引擎状态调用；
- `render_cache.cpp` 中对 `markdown_bytecode.h` 及 qjsc 数组的引用，改用
  `mdhtml_build_fingerprint()`（见 §4.1.2），并递增持久缓存格式版本；
- `markdown_view.h` 中 `MdRenderJob`/`MdHtmlResult` 前向声明和私有成员，
  改为 Qt 侧 `mdhtml_c_client` 句柄/结果结构；
- 测试中所有对 `qjs`、`3rdparty/quickjs-ng` 和旧渲染实现的依赖。

### 5.2 独立 CMake、资源和测试

`src/qt_markdown_view/CMakeLists.txt` 需要成为独立可配置入口：

- `project(qlitemd_qt_markdown_view LANGUAGES CXX)`；
- `find_package(Qt... COMPONENTS Core Gui Widgets Svg PrintSupport REQUIRED)`，
  支持 `QLITEMD_QT_MAJOR` 或已有 Qt target 推断；
- 独立模式 `find_package(qlitemd CONFIG REQUIRED)`，只使用
  `qlitemd::mdhtml_c` 和可选 `qlitemd::resvg`；
- 仓库顶层开发模式通过 option（例如 `QLITEMD_QT_IN_TREE=ON`）接入本地
  `qlitemd_mdhtml_c` 目标，但源码与公开头文件不能依赖 core 内部头；
- `QLITEMD_QT_ENABLE_RESVG` 控制编译期 resvg（见 §4.3）；
- 配置阶段调用 `extract_dependencies.cmake` 和
  `patch_dependencies.cmake` 处理 `third_party/` 的 litehtml/qlitehtml；
- `.qrc` 引用子包内 `resources/themes/`，不再使用 `../../resources/`；
- 测试迁到 `src/qt_markdown_view/tests/`，由 `QLITEMD_QT_BUILD_TESTS`
  控制，测试依赖的 googletest 通过子包内的固定源码/归档提供，不能依赖
  仓库根 `3rdparty/quickjs-ng` 或 `qjs`；
- 应用层测试 `tests/qt_md_viewer` 仍留在仓库，不进入 Qt 子包源码包。

主题资源归属调整：

- `resources/themes/light.css`、`dark.css` 移到
  `src/qt_markdown_view/resources/themes/`；
- `resources/` 根只保留核心 JS 载荷和 `resources/licenses/`；
- GPUI 和 Avalonia 在自己的 `apps/` 目录内维护主题/base.css 副本，更新
  `apps/gpui_md_viewer/rust/src/html.rs`、`apps/avalonia_md_viewer` 项目引用
  和 README。

---

## 6. 仓库与交付物布局建议

### 6.1 仓库内

```text
qlitemd/
├── src/
│   ├── mdhtml/                     core 源码
│   └── qt_markdown_view/           Qt 独立子包（纯 Qt 封装）
│       ├── resources/themes/
│       ├── third_party/            归档 + 解压/补丁脚本 + 补丁
│       └── tests/
├── 3rdparty/                       core 依赖、归档与补丁
│   ├── md4c-0.6.0.zip
│   ├── litehtml-0.10.tar.gz
│   ├── qlitehtml-<commit>.tar.gz
│   ├── patches/{md4c,litehtml,qlitehtml,quickjs,ratex}/
│   └── ...                        解压目录 git 忽略
├── apps/
│   ├── qt_md_viewer/               Qt 产品应用
│   ├── gpui_md_viewer/             GPUI 验证/参考应用
│   └── avalonia_md_viewer/         Avalonia 验证应用
├── resources/                      core JS 载荷与 licenses（不含 themes）
├── tests/                          core/打包/外部消费测试
├── cmake/                          顶层 CMake 辅助与 Config 模板
└── scripts/                        打包脚本
```

`examples/` 目录不再保留：

- `examples/avalonia_mdhtml` 迁移并更名为 `apps/avalonia_md_viewer`；同步更新
  `.gitignore`、GPUI 中硬编码的旧路径
  `apps/gpui_md_viewer/rust/src/mdhtml.rs`、`apps/gpui_md_viewer/README.md`；
- `examples/qt_widget_minimal` 删除，由 `tests/qt_markdown_view_consumer`
  的独立消费验证替代（见 §6.4）；
- `examples/minimal` 删除，由 `tests/sdk_consumer` 的已安装 SDK 消费验证
  替代；
- 顶层 CMake、`build.yml`、`release.yml` 和打包脚本中不再构建 examples。

### 6.2 core SDK 统一归档

不再按平台拆成多个产物，统一为一个 `tar.gz`：

```text
qlitemd-<version>-core-sdk.tar.gz
└── qlitemd-<version>-core-sdk/
    ├── win-x86/
    │   ├── bin/qlitemd_mdhtml_c.dll
    │   ├── bin/ratex_ffi.dll
    │   ├── bin/merman_ffi.dll
    │   ├── bin/resvg.dll            (可选组件，存在则带)
    │   ├── lib/qlitemd_mdhtml_c.lib
    │   ├── lib/resvg.dll.lib        (可选)
    │   ├── include/qlitemd/mdhtml_c.h
    │   ├── include/qlitemd/resvg.h  (可选)
    │   ├── lib/cmake/qlitemd/
    │   └── licenses/
    ├── win-x64/
    ├── linux-x64/
    │   ├── lib/libqlitemd_mdhtml_c.so
    │   ├── lib/libratex_ffi.so
    │   ├── lib/libmerman_ffi.so
    │   ├── lib/libresvg.so           (可选)
    │   ├── include/qlitemd/mdhtml_c.h
    │   ├── include/qlitemd/resvg.h   (可选)
    │   └── ...
    ├── linux-arm64/
    ├── CORE-SDK-INFO.txt
    └── ...
```

每个平台子目录都是可独立作为 `CMAKE_PREFIX_PATH` 的安装前缀；包内只包含
C ABI 动态库、`mdhtml_c.h`、运行时 DLL/SO、可选 resvg 组件、CMake 配置和
许可证，不再包含 `qlitemd::mdhtml`、`md4c`、`qjs` 静态库或 C++ 头文件。
归档外可附 `.sha256`。

### 6.3 分层源码包

源码包按层级命名和打包，不再沿用旧 `qt-src.zip`：

1. **core 源码包**：`qlitemd-<version>-core-src.tar.gz`
   - `CMakeLists.txt`、`cmake/qlitemdConfig.cmake.in`、
     `cmake/test_helpers.cmake`；
   - `src/mdhtml/`、`resources/*.js`、`resources/licenses/`；
   - `3rdparty/md4c-0.6.0.zip`、`3rdparty/quickjs-ng/`（或对应归档）、
     `3rdparty/resvg/`（可选组件）、`3rdparty/ratex/`、
     `3rdparty/merman/`、相关 patches 和许可证；
   - `tests/mdhtml/`、`tests/sdk_consumer/`、`tests/packaging/`；
   - `scripts/package_core_sdk.py`、`LICENSE`、`NOTICE`、`README*`；
   - 不包含 Qt、`qt_markdown_view`、`apps/`、litehtml/qlitehtml 和主题 CSS。

   core 源码包中的 CMake 支持自动识别“没有 Qt 子包”的源码布局：
  `src/qt_markdown_view` 不存在时自动关闭 Qt 构建选项；`Licenses`
  安装规则只在相应依赖/目录实际存在时执行，避免继续引用不存在的
  litehtml/qlitehtml/qwindowkit/fluentui 许可证路径。md4c 由
  `md4c-0.6.0.zip` 解压后参与构建，如有本地差异使用 `patches/md4c/`。

2. **Qt markdown_view 子包源码包**：
   `qlitemd-<version>-qt-markdown-view-src.tar.gz`
   - `src/qt_markdown_view/`（含子包 CMake、主题/qrc、tests）；
   - `third_party/litehtml-0.10.tar.gz`、
     `third_party/qlitehtml-<commit>.tar.gz`、`patches/qlitehtml/` 和
     解压/补丁脚本；
   - 依赖 core SDK（`find_package(qlitemd CONFIG REQUIRED)`）和消费方
     自己的 Qt；不包含 mdhtml、QuickJS、md4c、JS 载荷、`qjsc` 生成规则
     和完整 `qt_md_viewer` 应用；
   - 附带 `tests/qt_markdown_view/` 或由 `tests/qt_markdown_view_consumer`
     验证独立消费。

3. **完整源码包**：`qlitemd-<version>-full-src.tar.gz`
   - qlitemd 仓库完整源码：core、Qt 子包、`qt_md_viewer`、
     `apps/gpui_md_viewer`、`apps/avalonia_md_viewer`、全部 tests、脚本和文档；
   - GPUI 和 Avalonia 不单独发布源码包，只随此包提供。

`qt_md_viewer` 的 Windows 安装包及 PDB 仍作为独立二进制发布物保留；
依赖链为 `qt_md_viewer -> QtMarkdownView -> core_sdk`。

### 6.4 取消 examples 后的 CI、脚本和测试替换

以下位置必须一起修改，不能只删除 examples 目录：

- `.github/workflows/build.yml`：
  - 删除 `examples/minimal`、`examples/qt_widget_minimal` 的构建/运行；
  - 删除 `'examples/**/*.h'` 路径过滤，加入 `src/qt_markdown_view/**`、
    `apps/avalonia_md_viewer/**`；
  - 改用 `tests/sdk_consumer` 验证已安装 core SDK，用 Qt 子包测试/独立
    consumer 验证 Qt 层。
- `.github/workflows/release.yml`：
  - windows job 继续构建 `qt_md_viewer` 安装包和 PDB；
  - core SDK 各平台 job 改为上传平台 staging 目录；新增汇总 job 下载全部
    staging 后调用打包脚本生成单个
    `qlitemd-<version>-core-sdk.tar.gz`；
  - 新增/调整源码包 job，分别生成 core、qt-markdown-view、full 三个
    `tar.gz`；
  - 每个包解压后运行对应的外部消费测试，再交给 publish job 上传。
- `scripts/package_core_sdk.py`：
  - 从“单平台 zip”改为接收多个 `--stage <platform>=<dir>`，生成统一
    `tar.gz`，校验新 required 清单（无静态库；resvg 可选）；
  - `scripts/package_qt_source.py` 拆分为按层的
    `package_core_source.py`、`package_qt_markdown_view_source.py`、
    `package_full_source.py`，或由单一脚本以 `--layer` 参数实现；生成
    `.tar.gz` 及可选 `.sha256`。
- `tests/packaging/package_core_sdk_test.py`：更新为验证统一 tar.gz 多平台
  结构、无静态库、resvg 可选和三个源码包结构；移除旧 zip 命名断言。
- 新增外部消费测试：
  - `tests/sdk_consumer/`：不依赖树内 target，使用
    `find_package(qlitemd CONFIG REQUIRED)`、链接
    `qlitemd::mdhtml_c`，可选链接 `qlitemd::resvg`，渲染一个包含公式和
    Mermaid 的样例并校验 HTML/资产/大纲；CI 和本地打包验证用，替代
    `examples/minimal`；
  - `tests/qt_markdown_view_consumer/`：只依赖已安装 core SDK、Qt 和
    `src/qt_markdown_view` 源码包，创建 `QtMarkdownView` 并在
    `QT_QPA_PLATFORM=offscreen` 下加载样例，校验无渲染失败；替代
    `examples/qt_widget_minimal`；
  - 二者放在 `tests/` 中，不恢复 `examples/` 目录。

---

## 7. 迁移步骤

### 阶段 0：确认契约与依赖清单

- 产出 `QtMarkdownView` 使用点 → `mdhtml_c.h` 能力逐项对照表，明确新增
  `mdhtml_pipeline_status`/`mdhtml_build_fingerprint` 等接口；
- 确认 C ABI 新结构体字段和 `struct_size`/ABI 版本策略；
- 将 Avalonia 从 examples 迁入 `apps/avalonia_md_viewer`，更新 `.gitignore`、
  GPUI 路径、README；
- 确认归档来源与 SHA256：`litehtml-0.10.tar.gz`、`md4c-0.6.0.zip`、
  由 `D:\software\aa-sources\qlitehtml` 打包的 qlitehtml 归档；
- 对比当前 `3rdparty/{litehtml,qlitehtml,md4c}` 与上游归档，整理本地
  差异为 patch 文件。

验收：依赖对照表、归档清单和补丁清单完成，尚未改变运行时行为。

### 阶段 1：core_sdk C ABI、可选 resvg 与统一归档

- 增加 `mdhtml_lane_status`、`mdhtml_service_status`、
  `mdhtml_pipeline_status`、`mdhtml_build_fingerprint` 及相关测试；
- 保持 `qlitemd::mdhtml` 仅作为内部构建 target；从安装规则、
  `qlitemdConfig.cmake.in`、`package_core_sdk.py`、打包测试中移除静态库
  和 C++ SDK 头文件；
- resvg 改为 core 构建可选：顶层 CMake 缺 resvg 不再 `FATAL_ERROR`；
  安装 `resvg.h`、库和可选 `qlitemd::resvg` target；打包脚本/测试支持
  有/无 resvg；
- 将 `qlitemd_copy_runtime()` 移入 `qlitemdConfig.cmake` 定义，包含可选
  resvg 处理，并完善 Linux `$ORIGIN`/rpath 说明；
- 改造 `mdhtml_c` 的 ABI 测试和 GPUI/Avalonia binding；
- 生成单一 `qlitemd-<version>-core-sdk.tar.gz`，用
  `tests/sdk_consumer` 做外部消费验证；
- core 源码包按无 Qt 布局自洽，license 安装条件化，支持 md4c 归档解压。

验收：从统一 core SDK 解出平台前缀后，`tests/sdk_consumer` 仅
`find_package(qlitemd)` + `qlitemd::mdhtml_c` 即可构建运行；关闭/缺少 resvg
时 SDK 仍能构建，消费方可选择 QtSvg/Skia 或自行处理。

### 阶段 2：把 `src/qt_markdown_view` 改为纯 Qt 子包

- 目录更名 `src/markdown_view` -> `src/qt_markdown_view`，更新顶层
  CMake、tests、脚本、README、CLAUDE.md、docs 中全部引用；
- 用 `mdhtml_c_client` 替换 `MdHtmlPipeline`、`MdRenderJob`、
  `MdHtmlResult` 直接使用；公开类改为 `QtMarkdownView`，CMake target 改为
  `qlitemd::qt_markdown_view`，不保留旧类名/旧 target 别名；
- Qt 字体度量改为 `mdhtml_font_metrics` 回调实现；
- 删除旧渲染实现及对应测试，迁出 `FormulaRenderKey`/`MermaidRenderKey`/
  `MermaidRenderVariant`/`MermaidFontFamily` 到 `render_keys.*`；
- `render_cache.cpp` 改用 `mdhtml_build_fingerprint()`，清除对 qjsc 数组
  的引用并升级缓存格式版本；
- 用 `MarkdownRendererStatus` 的 Qt 侧构造逻辑接入 C ABI 状态，删除
  `HighlightEngineStatus()`/`FormulaEngineStatus()`/`MermaidEngineStatus()`
  调用，保证 `RenderStatusPanel` 正常；
- 主题 CSS 移入子包，更新 qrc、GPUI、Avalonia 路径；
- 子包 CMake 独立化，支持 `find_package(qlitemd)`、`QLITEMD_QT_ENABLE_RESVG`
  和 qlitehtml/litehtml 归档解压补丁；
- 新测试布局，删除 qjs/QuickJS 测试依赖；
- 删除 `examples/qt_widget_minimal` 和 `examples/minimal`，替换为
  `tests/qt_markdown_view_consumer` 与 `tests/sdk_consumer`。

验收：Qt 子包在只提供 core SDK 和 Qt 的环境中可独立配置、构建并跑通
无头测试；关闭 resvg 时使用 QtSvg 后端，不 include/link `resvg.h`；源码
中不存在对 core 内部源文件、QuickJS、md4c 或 JS 载荷的直接引用。

### 阶段 3：多 GUI 验证 core SDK

- 使用同一份统一 core SDK 跑通 `apps/gpui_md_viewer` 和
  `apps/avalonia_md_viewer`；
- 为 ABI 结构尺寸、版本号、异步取消、字体回调、状态接口、缓存指纹和资产
  访问补充契约测试；
- 评估 GPUI/Avalonia 的 SVG 光栅化是否切换/回退到 core SDK 的可选 resvg
  组件（没有 resvg 时保留各自 QtSvg/Skia 路线）；
- 记录各 GUI 遇到的 core 侧问题，优先通过 C ABI 修复而不是在单个 GUI
  中绕过。

验收：core SDK 小版本升级不修改 Qt/GPUI/Avalonia 链接清单即可完成兼容
验证；统一归档内各平台目录均可被对应应用消费。

### 阶段 4：更新发布、源码包和文档

- 发布统一 `tar.gz` 的 core SDK（无静态库，resvg 可选）；
- 发布 `core-src`、`qt-markdown-view-src`、`full-src` 三个源码包；
- 不再单独为 GPUI/Avalonia 生成源码包；
- 更新 `docs/qt-widget.md`、`docs/architecture.md`、README、
  README.zh-CN.md、NOTICE、CHANGELOG.md、CLAUDE.md 及 release workflow；
- 删除旧 `qt-src.zip` / 按平台 core SDK zip 的发布路径，如需兼容期先在
  release 文档中标注废弃；
- `qt_md_viewer` 继续保留产品安装包和 PDB。

---

## 8. 已确定与待定项

### 已确定

- core SDK 对外契约：`qlitemd::mdhtml_c` C ABI；不发布 `qlitemd::mdhtml`
  静态库和 C++ SDK 头文件；
- `qlitemd::mdhtml` 仅保留在仓库内部构建使用；
- C ABI 补齐 pipeline/引擎状态接口与缓存指纹接口；
- resvg 是 core SDK 公开可选组件，也是 Qt 子包的编译期可选依赖；没有
  resvg 时 Qt 侧降级到 QtSvg；
- 主题和渲染资源由各 GUI 渲染层/应用维护，Qt 主题移入
  `src/qt_markdown_view`；
- qlitehtml/litehtml/md4c 使用源码归档 + 解压后补丁，源码来自
  `D:\software\aa-sources`（qlitehtml 需打包为固定归档）；
- 取消 examples 目录，Avalonia 迁入 apps，`qt_widget_minimal`/`minimal`
  删除，由 `tests/` 中外部消费测试替代；
- core SDK 统一为单个多平台 `tar.gz`；
- 源码包按 core、qt-markdown-view、full 三层发布，GPUI/Avalonia 不单独
  发布源码包；
- 目录名确定为 `src/qt_markdown_view/`；
- 公开控件类名改为 `QtMarkdownView`，CMake target 改为
  `qlitemd::qt_markdown_view`，不保留旧类名/旧 target 别名；
- 产物命名采用：
  - `qlitemd-<version>-core-sdk.tar.gz`
  - `qlitemd-<version>-core-src.tar.gz`
  - `qlitemd-<version>-qt-markdown-view-src.tar.gz`
  - `qlitemd-<version>-full-src.tar.gz`

### 待定（实施时确认）

- qlitehtml 归档使用的具体上游 commit/tag 及 SHA256；
- 各产物是否统一附带 `.sha256`（建议附带）；
- `qlitehtml` 补丁中的历史本地改动在归档化后是否全部转成独立 patch 文件
  （实施时逐项核对）；
- 旧 `qt-src.zip` / 旧 core SDK 平台 zip 发布任务的移除时间点和迁移提示方式。
