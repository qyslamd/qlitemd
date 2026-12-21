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
- 库 target 名称为 `qlitemd_qt_markdown_view`，对外 alias 为
  `qlitemd::qt_markdown_view`；公开类名为 `QtMarkdownView`；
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
| qt_markdown_view 是纯 Qt 控件封装 | 正确 | 纯 Qt 封装，不包含 core 实现；通过 C ABI 依赖 core_sdk，不依赖 C++ 静态库 |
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

**core 侧前置工作**（在加 C ABI 前完成）：

- 为 `MdHighlightEngine`、`MdFormulaEngine`、`MdMermaidEngine` 增加线程安全
  的引擎状态查询：`loaded`、`permanently_failed`、`first_load_ms`；native
  后端与 QuickJS 后端分别记录状态；
- 为 `MdJsRuntime` 增加 QuickJS 堆内存统计接口，供 lane 汇总；
- 扩展 `MdTaskLane`，记录配置 worker 数、存活/失败 worker 数、队列等待数、
  正在处理数，并汇总每个 worker 的引擎状态与内存；
- `MdHtmlPipeline` 提供一次快照式状态查询，保证同一时刻的总数与 lane 数据
  来自同一快照。

建议新增（全部按 `struct_size` 版本化，只追加字段）：

```c
typedef struct mdhtml_lane_status {
  uint32_t struct_size;
  int workers;              /* 配置的 worker 数 */
  int alive;                /* 可用 worker 数 = workers - failed */
  int failed;               /* 引擎永久失败或线程退出的 worker 数 */
  int queued;               /* lane 队列中等待的任务数 */
  int processing;           /* 正在处理的任务数 */
  int loaded;               /* 至少一个 worker 已加载引擎 */
  int permanently_failed;   /* 所有 worker 的可用引擎均永久失败 */
  int64_t first_load_ms;    /* lane 内首个成功加载引擎的耗时 */
  int64_t js_memory_bytes;  /* 该 lane 各 worker QuickJS 堆内存合计 */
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

MDHTML_API void MDHTML_CALL
mdhtml_service_status_init(mdhtml_service_status* status);

MDHTML_API int MDHTML_CALL
mdhtml_pipeline_status(const mdhtml_pipeline* pipeline,
                       mdhtml_service_status* status);
```

语义约定：

- `mdhtml_service_status_init` 清零结构并写入当前库的 `struct_size` 以及三个
  内嵌 lane 的 `struct_size`；调用方可以只初始化、不填写字段。库写入时最多
  写入 `min(调用方传入的 struct_size, 库内 sizeof)`，并同步回填被覆盖的
  内嵌 `struct_size`；新增字段必须放在结构尾部。
- `mdhtml_pipeline_status` 成功返回 1，参数为空返回 0；结构只读快照，不
  阻塞 worker。`active_jobs/queued_tasks/running_tasks` 与旧
  `MdServiceStatus` 语义一致；各 lane 字段按上表聚合。
- 多 worker 聚合规则：
  - `failed` 统计引擎永久失败或线程退出的 worker 数，`alive = workers -
    failed`；
  - `loaded = 1` 当且仅当至少一个 worker 已成功加载引擎；
  - `first_load_ms` 取所有 worker 中最小非零首次加载耗时，尚未加载为 0；
  - `permanently_failed = 1` 当且仅当该 lane 的所有 worker 都没有可用后端；
    auto 模式下 native 失败但 QuickJS fallback 成功，不计入
    `permanently_failed`；
  - `js_memory_bytes` 为 lane 内各 worker QuickJS 堆内存之和；非 QuickJS
    后端计 0。
- `MdPipelineOptions` 的 worker 数/队列容量/worker 栈大小首版继续使用
  core 默认值（highlight 2、formula 2、mermaid 4、queue 256）；C ABI
  可以后续追加 `mdhtml_pipeline_create_with_options`，状态接口先报告实际
  生效的 worker 数。
- Qt 侧继续使用**进程级共享 pipeline 单例**（与现有 `CorePipeline()` 行为
  一致），由所有 `QtMarkdownView` 共享，创建后活到进程退出，不在退出阶段
  主动销毁以避免 worker/引擎析构顺序问题；字体度量回调的 `user_data` 必须
  活到 pipeline 之后。因此引擎 `loaded/permanently_failed/first_load_ms`
  是进程级状态，而 renders/failures/cache hits 等计数仍按视图维护。
- `QtMarkdownView::render_service_status()` 直接由 C ABI 状态转换；
  `MarkdownRenderContext::status()` 不再调用将被删除的
  `HighlightEngineStatus()`、`FormulaEngineStatus()`、
  `MermaidEngineStatus()`，改为合并 C ABI 状态与 Qt 侧按视图维护的计数。
  `RenderStatusPanel` 继续可用，显示语义从“每视图引擎状态”变为“进程共享
  pipeline 状态 + 当前视图计数”。
- 为状态接口和字段级行为补充 `tests/mdhtml/mdhtml_c_test.cpp`（覆盖
  `init`、嵌套 `struct_size`、多 worker 聚合、取消/空闲状态），并更新
  GPUI Rust binding、Avalonia P/Invoke binding 的 ABI 声明。

#### 4.1.2 补齐缓存指纹接口

Qt 子包删除 JS 字节码生成后，`render_cache.cpp` 不能再引用
`markdown_bytecode.h` 中的 `md_mj/md_mm/md_pb/md_ds` 数组。C ABI 提供
稳定指纹：

```c
/* 返回归库所有的 UTF-8 字符串；指针有效直到库卸载，调用方不得 free。
 * 线程安全、可重复调用，同一构建内值稳定。 */
MDHTML_API const char* MDHTML_CALL mdhtml_build_fingerprint(void);
```

内容定义：

- 包含 `MDHTML_VERSION_STRING`、`MDHTML_ABI_VERSION`、内置 JS 载荷
  （highlight/MathJax/mermaid/dom shim/path bbox）哈希、RaTeX/merman
  原生后端版本；
- 不包含平台名、Qt 版本、字体指纹或 SVG 后端，这些由 Qt 缓存 key 另行
  组合；
- Qt 持久缓存 key 使用 `mdhtml_build_fingerprint()`，并递增本地缓存格式
  版本，使旧缓存自动失效；禁止在 Qt 子包中复制或引用 core 的字节码符号；
- `tests/mdhtml/mdhtml_c_test.cpp` 断言非空、多次调用稳定、不同构建版本
  可区分（可用测试注入或版本字符串验证）。

#### 4.1.3 现有接口迁移注意点

- `mdhtml_c.h` 必须补齐稳定的枚举数值契约：为 `MdBlockKind`、`MdAssetKind`、
  `MdMermaidDiagram`、`MdAdmonitionKind`、`MdInlineFlag` 增加 C 常量/宏及
  完整数值说明（数值与 core `md_types.h` 一致，只追加不复用旧值）。Qt 侧
  不再 include `md_types.h` 做 `static_assert`，改为引用 `mdhtml_c.h` 中的
  C 常量和对应测试；GPUI/Avalonia binding 同步使用这些常量。
- `mdhtml_result_code_block_*` 暴露 `id`、`language`、`code`，没有
  `MdCodeBlock.index`；`qt_markdown_view` 的 copy 表必须以
  `mdhtml_result_code_block_id()` 的字符串作为 key，不能继续用
  `QString::number(block.index)`。
- `mdhtml_result_block_parent()` / `mdhtml_result_block_section()` 对非法
  索引返回 0，而合法顶层值是 -1；调用方必须先判断
  `index < mdhtml_result_block_count()`，再解释返回值。
- 结果访问器已覆盖 HTML、资产（id/kind/source/svg/width/height/display）、
  大纲、code blocks、结构化 blocks、front matter、stats；`MdSvgProfile`
  不进 C ABI，QtSvg 清理继续留在 Qt 渲染层。

### 4.2 运行时闭包和部署

core SDK 的包内提供明确的运行时文件清单（完整平台目录见 §6.2）：

- Windows 必需：`bin/qlitemd_mdhtml_c.dll`、`lib/qlitemd_mdhtml_c.lib`、
  `bin/ratex_ffi.dll`、`bin/merman_ffi.dll`；
- Linux 必需：`lib/libqlitemd_mdhtml_c.so`、`lib/libratex_ffi.so`、
  `lib/libmerman_ffi.so`；
- 可选 resvg：Windows `bin/resvg.dll`、`lib/resvg.dll.lib`；Linux
  `lib/libresvg.so`；两种平台均在存在时附带 `include/qlitemd/resvg.h`；
- 不再包含 `qlitemd_mdhtml.lib/.a`、`md4c.lib/.a`、`qjs.lib/.a`、
  `ratex_ffi.dll.lib`、`merman_ffi.dll.lib` 以及 `md_pipeline.h`/
  `md_types.h` 等 C++ 头文件；`ratex_ffi`/`merman_ffi` 只作为运行时文件
  部署，不再导出 imported target。

CMake 侧：

- `qlitemdConfig.cmake` 只导出：
  - `qlitemd::mdhtml_c`（必需，带 include 路径、`MDHTML_SHARED` 定义和
    导入库信息）；
  - `qlitemd::resvg`（可选，对应文件存在时定义，并设置
    `QLITEMD_RESVG_AVAILABLE` 变量）。
- 不再定义 `qlitemd::mdhtml`、`qlitemd::ratex`、`qlitemd::merman`；
  `qlitemd::mdhtml` 只作为仓库内部 target，`qlitemd_mdhtml_c` 在内部直接
  链接它；安装规则不再查找/安装 md4c/qjs 静态库和 C++ 公共头。
- `qlitemdConfig.cmake` 中定义安装版 `qlitemd_copy_runtime(target
  [RESVG])`：
  - 总是复制必需的 `ratex_ffi`、`merman_ffi` 运行库；
  - resvg 判定规则：未显式指定 `RESVG`/`NO_RESVG` 时，检查目标
    `LINK_LIBRARIES` 是否包含 `qlitemd::resvg`（或消费方显式传 `RESVG`），
    满足时一并复制 resvg 运行库；`NO_RESVG` 可强制排除；
  - 通过 POST_BUILD 复制到 `$<TARGET_FILE_DIR:target>`，仓库内
    `add_subdirectory` 模式使用同一规则和同一函数名。
- Linux 侧给 `qlitemd_mdhtml_c` 设置安装期 `INSTALL_RPATH "$ORIGIN"`，使其
  能从同目录 `lib/` 找到 `libratex_ffi.so`/`libmerman_ffi.so`；同时提供
  `qlitemd_copy_runtime` 供消费者把运行库复制到可执行文件目录。文档同时
  给出 `LD_LIBRARY_PATH` 和 helper 两种可验证命令；
- `tests/sdk_consumer` 必须覆盖 `qlitemd_copy_runtime` 复制后直接运行，
  以及 Linux `$ORIGIN`/`LD_LIBRARY_PATH` 路径；同时覆盖无 resvg 组件的
  消费构建。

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
- Qt 公开头文件提供可用性查询（名称为建议，实现时冻结）：
  ```cpp
  // markdown_types.h / qt_markdown_view.h
  bool IsSvgBackendAvailable(MarkdownSvgBackend backend);
  ```
  `kQtSvg` 始终可用；`kResvg` 仅在编译期启用且运行时库存在时返回 true。
  `apps/qt_md_viewer` 的 `settings_panel` 通过该公开 API 判断，不读取子包
  私有宏；
- `svg_rasterizer.h` 的 `RasterizeSvg`/`SvgIntrinsicSize` 增加统一的
  `EffectiveSvgBackend(backend)` 归一化：请求 resvg 但不可用时发出一次
  warning 并改用 QtSvg；默认参数仍可保持 `kResvg`，实际执行走归一化；
  直接调用 SVGRasterizer 的测试覆盖有/无 resvg 两条路径；
- `md_viewer_settings` 的默认值和恢复值按 `IsSvgBackendAvailable(kResvg)`
  归一化：resvg 不可用时默认 `kQtSvg`，已保存的 `kResvg` 在加载时降级为
  `kQtSvg`；相关测试在无 resvg 配置下调整断言（默认/归一化），有 resvg
  时保留原默认断言；
- 未启用 resvg 时：
  - `QtMarkdownView` 默认 `svg_backend()` 为 `kQtSvg`；
  - `SetSvgBackend(kResvg)` 明确发出 `qWarning` 并降级到 `kQtSvg`，
    `svg_backend()` 返回实际生效值；
  - `settings_panel` 的 SVG 后端下拉框禁用或隐藏 resvg 选项；
- 启用 resvg 时默认仍为 `kResvg`，可运行时切换 QtSvg；QtSvg 前的
  Mermaid 兼容清理保留；
- 顶层 qlitemd CMake 不再因为缺少 resvg 预编库而 `FATAL_ERROR`；以下位置
  全部条件化：`qlitemd_runtime_dlls`、`qlitemd_copy_runtime`、resvg 许可证
  安装、Windows resvg 导入库安装、`qlitemd::resvg` target 与
  `qlitemdConfig.cmake` 导出；
- CI 至少有一个 `QLITEMD_QT_ENABLE_RESVG=OFF`（或无 resvg stage）的构建/
  测试配置，保证降级路径不腐烂。

resvg 是 SDK 提供的可选能力，不是 `qlitemd_mdhtml_c` 的运行时链接依赖；
不使用 resvg 的宿主不应被迫部署它。

### 4.4 主题与渲染资源

- core_sdk 不包含主题 CSS、litehtml 基础样式或应用皮肤；
- 根 `resources/` 保留 core 所需的 JS 载荷（highlight/MathJax/Mermaid/
  dom shim/path bbox）和 JS 许可证；
- 主题 CSS `light.css`/`dark.css` 移到
  `src/qt_markdown_view/resources/themes/`，由 Qt 子包自己的
  `markdown_res.qrc` 引用；
- GPUI、Avalonia 各自维护自己的主题和 litehtml 基础样式，不强制共享同一份
  主题源：
  - GPUI 资源放到 `apps/gpui_md_viewer/rust/resources/themes/`（`light.css`、
    `dark.css`），更新 `rust/src/html.rs` 的 `include_str!` 相对路径；
  - Avalonia 资源放到 `apps/avalonia_md_viewer/resources/themes/` 和本地
    `base.css`，更新 `.csproj` 的复制/嵌入配置；
- `resources/` 根只保留 core JS 载荷和 `resources/licenses/`，不再保留
  `resources/themes/`；
- 同步更新引用路径：`src/qt_markdown_view/markdown_res.qrc`、GPUI
  `rust/src/html.rs`、`apps/avalonia_md_viewer` 项目文件和 README。

### 4.5 qlitehtml/litehtml/md4c 源码归档与补丁

采用与 `qwidget-new-ui` 一致的“归档 + 解压 + 补丁”管理方式，并在源码包
中保持同样的相对路径。

源码来源与归档要求：

- litehtml：`D:\software\aa-sources\litehtml-0.10.tar.gz`；
- md4c：`D:\software\aa-sources\md4c-0.6.0.zip`；
- qlitehtml：`D:\software\aa-sources\qlitehtml` 目录当前是 git 工作树，
  HEAD 为 `180e3eb`，且有未提交的 `CMakeLists.txt`/`src/CMakeLists.txt`
  改动以及 `local.cmake`、`run_app.*` 等未跟踪文件。**归档必须从干净提交
  生成**，例如：
  ```text
  git -C D:\software\aa-sources\qlitehtml archive --format=tar.gz \
    --prefix=qlitehtml-180e3eb/ -o qlitehtml-180e3eb.tar.gz 180e3eb
  ```
  不得直接打包当前工作树，避免带入 `local.cmake`、`run_app.*` 和
  `src/3rdparty/litehtml` 子模块副本；
- 归档后记录 commit/tag 和 SHA256；本地未提交的 `CMakeLists.txt` 改动如果
  确实必要，应转成 `patches/qlitehtml/` 中的 patch，否则不进入归档；
- 现有 `3rdparty/patches/qlitehtml/` 的补丁（0001-0013，缺 0007 不影响
  按名排序）按文件名顺序可以应用到 `180e3eb` 干净树；打包前先在该干净树
  上逐条执行 `git apply --check` 并按顺序验证最终结果；
- litehtml 与 `aa-sources/litehtml-0.10.tar.gz` 当前一致，md4c 与
  `aa-sources/md4c-0.6.0.zip` 的源码一致（仅缺少非源码/CI 文件），无需
  补丁；如后续出现本地差异再建 `patches/litehtml/`、`patches/md4c/`；
- `3rdparty/litehtml`、`3rdparty/qlitehtml`、`3rdparty/md4c` 源码目录不再
  作为受版本控制的源码树存在，迁移前把本地差异全部沉淀为 patch 文件。

权威布局（qwidget-new-ui 方式：归档留在 `3rdparty/`，配置阶段解压到同名
目录，解压目录 gitignored）：

```text
# qlitemd 仓库根/完整源码包
3rdparty/
├── md4c-0.6.0.zip                 core 依赖归档
├── litehtml-0.10.tar.gz           Qt/GPUI 共用的 litehtml 归档
├── qlitehtml-180e3eb.tar.gz       Qt 子包依赖归档
├── googletest-<version>.tar.gz    Qt 子包测试依赖（仅需要测试时）
├── patches/
│   ├── md4c/                      若有本地差异
│   ├── litehtml/                  若有本地差异
│   └── qlitehtml/                 0001-... 现有补丁集
├── md4c-0.6.0/                    配置阶段解压生成，git 忽略
├── litehtml-0.10/                 配置阶段解压生成，git 忽略
└── qlitehtml-180e3eb/             配置阶段解压生成，git 忽略
```

统一规则：

- 仓库内根 `3rdparty/` 是唯一权威来源；Qt 子包独立源码包在包根提供同样的
  `3rdparty/`（归档 + patches）和 `cmake/`（脚本）；仓库内不再维护单独的
  `src/qt_markdown_view/third_party/`；
- Qt 子包 CMake 使用变量 `QLITEMD_QT_THIRD_PARTY_DIR`：
  - 显式设置时使用该目录；
  - 未设置时默认 `<subpackage>/../../3rdparty`（仓库内为仓库根，独立源码包
    根目录结构相同），因此仓库与包内相对路径一致；
- 脚本位置：仓库根 `cmake/extract_dependencies.cmake`、
  `cmake/patch_dependencies.cmake`；Qt 独立源码包在包根 `cmake/` 携带
  同名脚本，子包 CMake 优先使用 `${QLITEMD_QT_THIRD_PARTY_DIR}/../cmake/`
  下的脚本，找不到时回退仓库根 `cmake/`；
- 构建流程：
  1. `extract_dependencies.cmake` 检查归档存在，解压到 `3rdparty/<archive
     stem>/`（去掉单层顶层目录）；使用 `cmake -E tar xf`（支持
     tar/tar.gz/zip），必要时按 qwidget-new-ui 优先 7z；已存在且 stamp 有效
     则跳过；支持 `QLITEMD_THIRDPARTY_EXTRACT_ROOT` 覆盖解压根到构建目录，
     适应只读源码目录；
  2. `patch_dependencies.cmake` 按文件名排序应用补丁，工作目录为解压后的
     库根目录（qlitehtml 用 `qlitehtml-180e3eb/` 根目录）；命令为
     `git -c core.autocrlf=false apply --ignore-whitespace -p1`，并设置
     `GIT_CEILING_DIRECTORIES` 防 git 向上找到主仓 `.git`；
  3. 每个补丁成功后写 `.patch_applied_<stem>` 标记；标记中记录归档 SHA256
     和补丁列表哈希，归档或补丁变化时自动重新解压/重放；
  4. 配置阶段要求机器有 `git`；`arm64_focal.sh` 必须把 `git` 加入 apt
     安装列表（当前脚本缺少），CI 其他环境已有 git；无 git 环境需提供预
     解压目录或明确报错；
  5. 许可证安装从解压目录读取，不依赖被删除的受控源码树路径。

GPUI 获取 litehtml 的方式：

- `apps/gpui_md_viewer/CMakeLists.txt` 不再直接 `add_subdirectory` 仓库根
  `3rdparty/litehtml`；改为先调用根目录的 `extract_dependencies.cmake` /
  `patch_dependencies.cmake`（或检查预解压目录），指向
  `${QLITEMD_THIRDPARTY_DIR}/litehtml-0.10` 作为 litehtml 源目录和 include
  路径；`build_native.bat` 在配置前执行同样的提取步骤；
- 独立构建 GPUI 时通过 `QLITEMD_THIRDPARTY_DIR` 或归档路径指定 litehtml
  归档；完整源码包默认使用仓库根 `3rdparty/`。

补丁归属：md4c 补丁属于 core 源码包；qlitehtml/litehtml 补丁属于 Qt
子包。独立 Qt 源码包在包根 `3rdparty/` 携带归档、补丁和
`patches/qlitehtml/`；GPUI 使用仓库根脚本和同一份 litehtml 归档。

---

## 5. qt_markdown_view 独立子包改造清单

### 5.1 文件保留、迁移和删除

保留并改造为纯 Qt / C ABI：

- `markdown_view.*`（公开类 `QtMarkdownView`；文件是否改名为
  `qt_markdown_view.h/.cpp` 见 §8 待定项）、`markdown_theme.*`、
  `markdown_types.h`；
- `render_cache.*`、`render_diagnostics.*`、`markdown_render_context.*`、
  `markdown_render_context_internal.h`（删除旧引擎状态函数声明，保留
  `RenderCache`/`PixmapCacheEntry`/`MarkdownRenderContextState`）；
- `svg_rasterizer.*`、`mermaid_svg_cleanup.*`、`html_escape.h`；
- `qt_md_font_metrics.*`（改为实现 `mdhtml_font_metrics` 回调并通过
  `mdhtml_pipeline_create_with_metrics` 传入）；
- `markdown_res.qrc` 和 `resources/themes/`；
- `readme.md`（同步更新为 `QtMarkdownView` 与
  `qlitemd::qt_markdown_view` 的说明）。

新增 Qt 侧薄封装：

- `mdhtml_c_client.*`：RAII 封装 `mdhtml_pipeline*`、`mdhtml_job*`、
  `mdhtml_result*`，负责创建/销毁、进度回调、取消、等待和结果访问；
  注意 `mdhtml_job_destroy` 不能与 `mdhtml_job_wait` 并发调用，取消后必须
  在等待线程结束后销毁；
- 进程级共享 pipeline 单例（保持现有 `CorePipeline()` 语义）：所有
  `QtMarkdownView` 共享同一 `mdhtml_pipeline*`，创建后活到进程退出；
  `mdhtml_font_metrics` 的 `user_data` 生命周期长于 pipeline；
- `render_keys.*`：从待删除的旧渲染器迁出并完整保留以下辅助函数：
  - 计算公式 key：`FormulaRenderKey`、`FormulaBackendToken`、
    `PickCjkFamily`、`FontFingerprint`；
  - 计算 Mermaid key：`MermaidRenderKey`、`MermaidRenderVariant`、
    `MermaidBackendToken`、`MermaidFontFamily`；
  - `FormulaNativeVersion`、`MermanVersion` 不再在 Qt 侧维护版本号，统一
    改由 `mdhtml_build_fingerprint()` 承担后端/载荷版本变化；
  - 内存 token key 与磁盘缓存 key 职责分离：内存 key 包含源码、主题、
    渲染选项；磁盘 key 额外包含 `mdhtml_build_fingerprint()`、SVG 后端和
    本地缓存格式版本；
- 结果转换辅助：将 `MdAsset`/outline/blocks/code blocks 转为 Qt 结构，
  code block copy key 使用 `mdhtml_result_code_block_id()`；枚举值使用
  `mdhtml_c.h` 的 C 常量。

删除或迁出（相关测试同步删除/迁移到 mdhtml 测试）：

- `markdown_to_html.*`、`code_highlighter.*`、`formula_renderer.*`、
  `mermaid_renderer.*`、`merman_renderer.*`、`js_runtime.*`、
  `markdown_engine_state.h`、`markdown_bytecode.h`、`render_service.*`、
  `markdown_render_tasks.*`、`heading_ids.h`（旧链路已无调用，直接删除）；
- `markdown_view.cpp` 中对上述头文件的 include 和旧引擎状态调用；
- `render_cache.cpp` 中对 `markdown_bytecode.h` 及 qjsc 数组的引用，改用
  `mdhtml_build_fingerprint()`（见 §4.1.2），并递增持久缓存格式版本；
- `markdown_view.h` 中 `MdRenderJob`/`MdHtmlResult` 前向声明和私有成员，
  改为 Qt 侧 `mdhtml_c_client` 句柄/结果结构；
- 测试中所有对 `qjs`、`3rdparty/quickjs-ng` 和旧渲染实现的依赖；
- 同步更新 `apps/qt_md_viewer`、`tests/qt_md_viewer`、`tests/support`
  中的旧类名 `MarkdownView`、旧 target `qlitemd::markdown_view`、旧 include
  路径和 `src/markdown_view/readme.md` 中的旧说明。

### 5.2 独立 CMake、资源和测试

`src/qt_markdown_view/CMakeLists.txt` 需要成为独立可配置入口：

- `project(qlitemd_qt_markdown_view LANGUAGES CXX)`，库 target 为
  `qlitemd_qt_markdown_view`，alias `qlitemd::qt_markdown_view`；
- `find_package(Qt... COMPONENTS Core Gui Widgets Svg PrintSupport REQUIRED)`，
  支持 `QLITEMD_QT_MAJOR` 或已有 Qt target 推断；
- 独立模式 `find_package(qlitemd CONFIG REQUIRED)`，只使用
  `qlitemd::mdhtml_c` 和可选 `qlitemd::resvg`；
- 仓库顶层开发模式通过 option（例如 `QLITEMD_QT_IN_TREE=ON`）接入本地
  `qlitemd_mdhtml_c` 目标，但源码与公开头文件不能依赖 core 内部头；
- `QLITEMD_QT_ENABLE_RESVG` 控制编译期 resvg（见 §4.3），并通过公开
  `IsSvgBackendAvailable()` 向应用暴露可用性；
- `QLITEMD_QT_THIRD_PARTY_DIR` 指向 `3rdparty/`（默认
  `${CMAKE_CURRENT_SOURCE_DIR}/../../3rdparty`，仓库和独立源码包布局一致）；
  配置阶段使用 `${QLITEMD_QT_THIRD_PARTY_DIR}/../cmake/extract_dependencies.cmake`
  和 `patch_dependencies.cmake`（找不到时回退仓库根 `cmake/`）处理
  litehtml/qlitehtml 归档和补丁；
- `.qrc` 引用子包内 `resources/themes/`，不再使用 `../../resources/`；
- 测试迁到 `src/qt_markdown_view/tests/`，由 `QLITEMD_QT_BUILD_TESTS`
  控制；测试自包含内容必须包括：
  - 迁入子包的 `tests/support/markdown_test_wait.h`（或子包内等价位置）；
  - 拷贝到子包 `cmake/test_helpers.cmake` 的 `add_unit_test` 辅助；
  - 固定版本 `3rdparty/googletest-<version>.tar.gz`（仅启用测试时解压）；
  - `test_qlitehtml_image`/`test_qlitehtml_selection` 的 include 和链接
    指向解压后的 `qlitehtml-180e3eb/src`，不依赖仓库根固定目录；
  - 不依赖 `qjs`、QuickJS 头目录或旧渲染实现；
- 应用层测试 `tests/qt_md_viewer` 仍留在仓库，不进入 Qt 子包源码包，但
  Qt 子包源码包包含 `src/qt_markdown_view/tests/` 作为子包测试。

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
│       └── tests/
├── 3rdparty/                       唯一权威第三方依赖目录
│   ├── md4c-0.6.0.zip
│   ├── litehtml-0.10.tar.gz
│   ├── qlitehtml-180e3eb.tar.gz
│   ├── googletest-<version>.tar.gz   Qt 子包测试依赖
│   ├── patches/{md4c,litehtml,qlitehtml,quickjs,ratex}/
│   └── ...                         解压目录 git 忽略
├── apps/
│   ├── qt_md_viewer/               Qt 产品应用
│   ├── gpui_md_viewer/             GPUI 验证/参考应用
│   └── avalonia_md_viewer/         Avalonia 验证应用
├── demo/shell/                     保留的手动外壳验证 Demo（仅开发辅助）
├── resources/                      core JS 载荷与 licenses（不含 themes）
├── tests/                          core/打包/外部消费测试
├── cmake/                          CMake 辅助、Config 模板、解压/补丁脚本
└── scripts/                        打包脚本
```

`demo/shell/` 保留说明：

- 它是 QWindowKit/FluentTitleBar 手动验证 Demo，不进入 core SDK、core 源码包
  或 Qt 子包源码包；`QLITEMD_BUILD_SHELL_DEMOS` 继续保持默认 OFF；
- 完整源码包包含 `demo/shell/`，并在 README 中注明仅作开发辅助；
- 不把 Demo 放到 `tests/`，不接入 CTest。

`examples/` 目录不再保留：

- `examples/avalonia_mdhtml` 迁移并更名为 `apps/avalonia_md_viewer`；同步更新
  `.gitignore`、GPUI 中硬编码的旧路径
  `apps/gpui_md_viewer/rust/src/mdhtml.rs`、`apps/gpui_md_viewer/README.md`；
  Avalonia `.csproj` 的 `RootNamespace`/`AssemblyName`/输出 exe 名和 README
  中的 `AvaloniaMdhtml.exe` 路径一并改为 `avalonia_md_viewer` 对应名称，
  GPUI 的回退搜索路径同步更新；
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

core SDK 校验清单（`package_core_sdk.py`）：

- 各平台必需：
  - Windows：`bin/qlitemd_mdhtml_c.dll`、`lib/qlitemd_mdhtml_c.lib`、
    `bin/ratex_ffi.dll`、`bin/merman_ffi.dll`、`include/qlitemd/mdhtml_c.h`、
    `lib/cmake/qlitemd/qlitemdConfig.cmake`、
    `qlitemdConfigVersion.cmake`、`LICENSE`、`NOTICE`、第三方许可证；
  - Linux：`lib/libqlitemd_mdhtml_c.so`、`lib/libratex_ffi.so`、
    `lib/libmerman_ffi.so`、`include/qlitemd/mdhtml_c.h`、CMake 配置和许可证；
- 各平台可选（resvg 组件，存在才校验）：`bin/resvg.dll`、
  `lib/resvg.dll.lib`、`include/qlitemd/resvg.h` 或 `lib/libresvg.so`、
  resvg 许可证/版本文件；
- 明确不要求：`qlitemd_mdhtml.lib/.a`、`md4c.lib/.a`、`qjs.lib/.a`、
  `ratex_ffi.dll.lib`、`merman_ffi.dll.lib`、c++ 头文件
  （`md_pipeline.h`/`md_types.h` 等）；
- `qlitemdConfig.cmake` 只定义 `qlitemd::mdhtml_c` 和可选
  `qlitemd::resvg`，并导出 `QLITEMD_RESVG_AVAILABLE` 变量。

### 6.3 分层源码包

源码包按层级命名和打包，不再沿用旧 `qt-src.zip`：

1. **core 源码包**：`qlitemd-<version>-core-src.tar.gz`
   - `CMakeLists.txt`、`cmake/qlitemdConfig.cmake.in`、
     `cmake/test_helpers.cmake`、`cmake/extract_dependencies.cmake`、
     `cmake/patch_dependencies.cmake`；
   - `src/mdhtml/`、`resources/*.js`、`resources/licenses/`；
   - `3rdparty/md4c-0.6.0.zip`、`3rdparty/quickjs-ng/`（或对应归档）、
     `3rdparty/resvg/`（可选组件）、`3rdparty/ratex/`、
     `3rdparty/merman/`、相关 patches 和许可证；
   - `tests/mdhtml/`、`tests/sdk_consumer/`、`tests/packaging/`；
   - `scripts/package_core_sdk.py`、`LICENSE`、`NOTICE`、`README*`；
   - 不包含 Qt、`qt_markdown_view`、`apps/`、`demo/`、litehtml/qlitehtml 和
     主题 CSS。

   core 源码包中的 CMake 支持自动识别“没有 Qt 子包”的源码布局：
  `src/qt_markdown_view` 不存在时自动关闭 Qt 构建选项；`Licenses`
  安装规则只在相应依赖/目录实际存在时执行，避免继续引用不存在的
  litehtml/qlitehtml/qwindowkit/fluentui 许可证路径。md4c 由
  `md4c-0.6.0.zip` 解压后参与构建，如有本地差异使用 `patches/md4c/`。

2. **Qt qt_markdown_view 子包源码包**：
   `qlitemd-<version>-qt-markdown-view-src.tar.gz`
   - 包根布局与仓库保持一致，便于子包相对路径直接工作：
     ```text
     qlitemd-<version>-qt-markdown-view-src/
     ├── cmake/
     │   ├── extract_dependencies.cmake
     │   ├── patch_dependencies.cmake
     │   └── test_helpers.cmake
     ├── 3rdparty/
     │   ├── litehtml-0.10.tar.gz
     │   ├── qlitehtml-180e3eb.tar.gz
     │   ├── googletest-<version>.tar.gz
     │   └── patches/qlitehtml/*.patch
     └── src/qt_markdown_view/
         ├── CMakeLists.txt
         ├── resources/themes/
         └── tests/
     ```
   - 依赖 core SDK（`find_package(qlitemd CONFIG REQUIRED)`）和消费方
     自己的 Qt；不包含 mdhtml、QuickJS、md4c、JS 载荷、`qjsc` 生成规则
     和完整 `qt_md_viewer` 应用；
   - 子包测试自包含（`markdown_test_wait.h`、`test_helpers.cmake`、
     googletest 归档、解压后的 qlitehtml include 路径）；
   - 由 `tests/qt_markdown_view_consumer` 验证独立消费；子包内测试位于
     `src/qt_markdown_view/tests/`，不再另设 `tests/qt_markdown_view/` 路径。

3. **完整源码包**：`qlitemd-<version>-full-src.tar.gz`
   - qlitemd 仓库完整源码：core、Qt 子包、`qt_md_viewer`、
     `apps/gpui_md_viewer`、`apps/avalonia_md_viewer`、`demo/shell/`、
     全部 tests、脚本和文档；
   - 排除 `.git/`、构建目录、`temp/`、`dist/`、`stage/`、`.cache/`、
     `.vs/`、Avalonia `bin/`/`obj/`、Rust `target/` 等本地产物；
   - GPUI 和 Avalonia 不单独发布源码包，只随此包提供。

`qt_md_viewer` 的 Windows 安装包及 PDB 仍作为独立二进制发布物保留；
依赖链为 `qt_md_viewer -> QtMarkdownView -> core_sdk`。

### 6.4 取消 examples 后的 CI、脚本和测试替换

以下位置必须一起修改，不能只删除 examples 目录：

- `.github/workflows/build.yml`：
  - 删除 `examples/minimal`、`examples/qt_widget_minimal` 的构建/运行；
  - 删除 `'examples/**/*.h'` 路径过滤，加入 `src/qt_markdown_view/**`、
    `apps/avalonia_md_viewer/**`；
  - Windows 构建 `tests/sdk_consumer` 时通过 `qlitemd_copy_runtime` 复制
    `ratex_ffi`/`merman_ffi`/可选 `resvg` 后直接运行，或用 `PATH` 指向
    stage `bin/`；Linux 覆盖 `LD_LIBRARY_PATH` 和安装期 `$ORIGIN` 两种
    方式；
  - 至少增加一个关闭 resvg 的构建/测试配置（`QLITEMD_QT_ENABLE_RESVG=OFF`
    或无 resvg stage），验证 QtSvg 降级路径；
  - 运行子包内无头测试 `src/qt_markdown_view/tests` 和
    `tests/qt_markdown_view_consumer`。
- `.github/scripts/arm64_focal.sh` 与 `.github/workflows/arm64-focal.yml`：
  - `arm64_focal.sh` 的 apt 安装列表增加 `git`，或者提前准备已解压并打过
    补丁的第三方目录；工作流同步移除 examples 相关步骤。
- `.github/workflows/release.yml`：
  - `windows-x64` job 继续构建 `qt_md_viewer` 安装包和 PDB，并构建/运行
    `tests/qt_markdown_view_consumer`（使用 Qt 子包源码包 + core SDK）；
  - `core-sdk-windows`（x86/x64）和 `core-sdk-linux`（x64/arm64）job 安装
    `Development + Licenses` 到平台 stage 目录并上传 staging artifact；
    Windows 只安装 `qlitemd_mdhtml_c` 导入库和运行时 DLL，不安装旧静态库/
    C++ 头文件；resvg 文件按可选组件处理；
  - 新增 `core-sdk-package`（或合并进 publish）job：下载全部平台 stage，
    执行
    `python scripts/package_core_sdk.py --version <v> --stage win-x86=<dir>
    --stage win-x64=<dir> --stage linux-x64=<dir>
    --stage linux-arm64=<dir> --out dist`
    生成 `qlitemd-<version>-core-sdk.tar.gz`；解压每个平台前缀后配置并
    运行 `tests/sdk_consumer`，覆盖有/无 resvg 和 runtime helper；
  - 新增/调整源码包 job：
    - core：`scripts/package_core_source.py` 生成
      `qlitemd-<version>-core-src.tar.gz`，解压后按无 Qt 布局配置/构建
      core 与 `tests/mdhtml`，并运行 `tests/packaging`；
    - Qt 子包：`scripts/package_qt_markdown_view_source.py` 生成
      `qlitemd-<version>-qt-markdown-view-src.tar.gz`，解压 core SDK 与 Qt
      子包后配置/构建 `tests/qt_markdown_view_consumer`（`QT_QPA_PLATFORM=offscreen`）
      并运行；
    - full：`scripts/package_full_source.py` 生成
      `qlitemd-<version>-full-src.tar.gz`，验证解压后的顶层 CMake 配置和
      Qt 子包测试；
  - `publish` job 的 `files:` 改为：
    `dist/*-setup.exe`、`dist/*-pdb.zip`、
    `dist/*-core-sdk.tar.gz`、`dist/*-core-src.tar.gz`、
    `dist/*-qt-markdown-view-src.tar.gz`、`dist/*-full-src.tar.gz` 及对应
    `.sha256`；删除旧的 `*-core-sdk-*.zip`、`*-qt-src.zip` 上传列表。
- `scripts/package_core_sdk.py`：
  - 从“单平台 zip”改为接收多个 `--stage <platform>=<dir>`，生成统一
    `tar.gz`，校验 §6.2 的新 required/optional 清单（无静态库；resvg
    可选），并支持 `--out` 与可选 `--sha256`；
  - `scripts/package_qt_source.py` 拆除，改为上述三个按层打包脚本（或
    单一脚本 `--layer core|qt-markdown-view|full`）；打包规则：
    - core 源码包排除 `apps/`、`demo/`、`src/qt_markdown_view/`、litehtml/
      qlitehtml、主题 CSS；
    - Qt 源码包只收 `src/qt_markdown_view`、主题、`3rdparty` 的
      litehtml/qlitehtml/googletest 归档与补丁、`cmake` 脚本、consumer
      测试，不收 `apps/`、`demo/`、core 源码/JS 载荷；
    - full 源码包收完整仓库，排除 `.git`、构建目录、`temp/`、`dist/`、
      `stage/`、`.cache/`、`.vs/`、Avalonia `bin/`/`obj/`、Rust
      `target/`；包含 `demo/shell/`。
- `tests/packaging/package_core_sdk_test.py`：更新为验证统一 tar.gz 多平台
  结构、无静态库、resvg 可选和三个源码包结构；移除旧 zip 命名断言。
  新增/扩展测试覆盖 `package_core_source.py`、
  `package_qt_markdown_view_source.py`、`package_full_source.py` 的排除项、
  文件名和 SHA256。
- 新增外部消费测试（放在 `tests/`，不恢复 `examples/`）：
  - `tests/sdk_consumer/`：不依赖树内 target，使用
    `find_package(qlitemd CONFIG REQUIRED)`、链接
    `qlitemd::mdhtml_c`，可选链接 `qlitemd::resvg`，渲染包含公式和
    Mermaid 的样例并校验 HTML/资产/大纲；同时覆盖 `qlitemd_copy_runtime`
    复制后直接运行、Linux `$ORIGIN` 与 `LD_LIBRARY_PATH`、无 resvg 构建。
    替代 `examples/minimal`；
  - `tests/qt_markdown_view_consumer/`：只依赖已安装 core SDK、Qt 和
    `src/qt_markdown_view` 源码包（包根 `QLITEMD_QT_THIRD_PARTY_DIR` 指向
    包内 `3rdparty/`），创建 `QtMarkdownView` 并在
    `QT_QPA_PLATFORM=offscreen` 下加载样例，校验无渲染失败；替代
    `examples/qt_widget_minimal`。

---

## 7. 迁移步骤

### 阶段 0：确认契约与依赖清单

- 产出 `QtMarkdownView` 使用点 → `mdhtml_c.h` 能力逐项对照表，明确新增
  `mdhtml_pipeline_status`/`mdhtml_service_status_init`/
  `mdhtml_build_fingerprint` 等接口和枚举数值常量；
- 确认 C ABI 新结构体字段、嵌套 `struct_size` 协议和 ABI 版本策略（建议
  保持 `MDHTML_ABI_VERSION=5`，因为新增函数/结构不改旧布局；若调整既有
  结构或要求新旧 binding 强门槛再讨论升 6）；
- 确定 Qt 公开头文件命名（建议同步为 `qt_markdown_view.h/.cpp`）、
  `QtMarkdownView` 共享 pipeline 生命周期和 `qlitemd_copy_runtime` 的
  resvg 自动检测规则；
- 将 Avalonia 从 examples 迁入 `apps/avalonia_md_viewer`，更新 `.gitignore`、
  GPUI 路径、`.csproj`/程序集名、README；
- 确认归档来源与 SHA256：`litehtml-0.10.tar.gz`、`md4c-0.6.0.zip`、
  用 `git archive 180e3eb` 从干净提交生成的 `qlitehtml-180e3eb.tar.gz`；
- 对比当前 `3rdparty/{litehtml,qlitehtml,md4c}` 与上游归档，整理本地差异
  为 patch 文件；验证 qlitehtml 补丁按顺序可在干净归档上 `git apply
  --check`；
- 明确 `demo/shell/` 保留且不进 core/Qt 源码包。

验收：依赖对照表、归档清单、补丁清单和上述决策完成，尚未改变运行时行为。

### 阶段 1：core_sdk C ABI、可选 resvg 与统一归档

- 先补齐 core 侧状态来源：三个引擎的线程安全状态查询、`MdJsRuntime` 内存
  统计、`MdTaskLane` 聚合；再增加 `mdhtml_lane_status`、
  `mdhtml_service_status`、`mdhtml_service_status_init`、
  `mdhtml_pipeline_status`、`mdhtml_build_fingerprint` 及相关测试；
- 在 `mdhtml_c.h` 增加 block/asset/mermaid/admonition/inline flags 的稳定
  C 数值常量，并补测试；GPUI/Avalonia binding 同步；
- 保持 `qlitemd::mdhtml` 仅作为内部构建 target；从安装规则、
  `qlitemdConfig.cmake.in`、`package_core_sdk.py`、打包测试中移除静态库
  和 C++ SDK 头文件；config 只导出 `qlitemd::mdhtml_c` 与可选
  `qlitemd::resvg`，不再导出 `qlitemd::ratex`/`qlitemd::merman`；
- resvg 改为 core 构建可选：顶层 CMake 缺 resvg 不再 `FATAL_ERROR`；
  安装 `resvg.h`、库和可选 `qlitemd::resvg` target；`qlitemd_runtime_dlls`/
  `qlitemd_copy_runtime`/license/import lib 安装全部条件化；打包脚本/测试
  支持有/无 resvg；
- 将 `qlitemd_copy_runtime(target [RESVG])` 移入 `qlitemdConfig.cmake`
  定义，明确 resvg 自动检测/显式参数规则，并完善 Linux
  `INSTALL_RPATH "$ORIGIN"` 与 `LD_LIBRARY_PATH` 说明；
- 改造 `mdhtml_c` 的 ABI 测试和 GPUI/Avalonia binding；
- 生成单一 `qlitemd-<version>-core-sdk.tar.gz`，用
  `tests/sdk_consumer` 做外部消费验证（含 helper、`$ORIGIN`、无 resvg）；
- core 源码包按无 Qt 布局自洽，license 安装条件化，支持 md4c 归档解压，
  补齐 `extract_dependencies.cmake`/`patch_dependencies.cmake` 和
  `tests/support`。

验收：从统一 core SDK 解出平台前缀后，`tests/sdk_consumer` 仅
`find_package(qlitemd)` + `qlitemd::mdhtml_c` 即可构建运行；关闭/缺少 resvg
时 SDK 仍能构建，消费方可选择 QtSvg/Skia 或自行处理。

### 阶段 2：把 `src/qt_markdown_view` 改为纯 Qt 子包

- 目录更名 `src/markdown_view` -> `src/qt_markdown_view`，更新顶层
  CMake、tests、脚本、README、CLAUDE.md、docs、`apps/qt_md_viewer`、
  `tests/qt_md_viewer`、`tests/support` 中全部引用；
- 用 `mdhtml_c_client` 替换 `MdHtmlPipeline`、`MdRenderJob`、
  `MdHtmlResult` 直接使用；公开类改为 `QtMarkdownView`，库 target 改为
  `qlitemd_qt_markdown_view` / alias `qlitemd::qt_markdown_view`，不保留
  旧类名/旧 target 别名；
- Qt 字体度量改为 `mdhtml_font_metrics` 回调实现；进程级共享 pipeline
  单例保持所有视图共享；
- 删除旧渲染实现及对应测试，按 §5.1 完整迁移 `render_keys.*`（含
  `FormulaBackendToken`、`MermaidBackendToken`、`PickCjkFamily`、
  `FontFingerprint` 等，移除 `FormulaNativeVersion`/`MermanVersion`）；
- `render_cache.cpp` 改用 `mdhtml_build_fingerprint()`，清除对 qjsc 数组
  的引用并升级缓存格式版本；
- 用 `MarkdownRendererStatus` 的 Qt 侧构造逻辑接入 C ABI 状态，删除
  `HighlightEngineStatus()`/`FormulaEngineStatus()`/`MermaidEngineStatus()`
  调用，保留公开的 `IsSvgBackendAvailable()` 和状态面板正常；
- 主题 CSS 移入子包，更新 qrc、GPUI（`rust/resources/themes` +
  `include_str!`）、Avalonia（自有 `resources/themes` + `base.css`）路径；
- 子包 CMake 独立化，支持 `find_package(qlitemd)`、`QLITEMD_QT_ENABLE_RESVG`、
  `QLITEMD_QT_THIRD_PARTY_DIR` 和 qlitehtml/litehtml 归档解压补丁；
- 新测试布局自包含（`markdown_test_wait.h`、`test_helpers.cmake`、
  googletest 归档、qlitehtml 解压 include 路径、无 resvg 断言），删除
  qjs/QuickJS 测试依赖；
- GPUI/litehtml 接入改为调用仓库根提取脚本并指向解压目录；
- 删除 `examples/qt_widget_minimal` 和 `examples/minimal`，替换为
  `tests/qt_markdown_view_consumer` 与 `tests/sdk_consumer`。

验收：Qt 子包在只提供 core SDK 和 Qt 的环境中可独立配置、构建并跑通
无头测试；关闭 resvg 时使用 QtSvg 后端，不 include/link `resvg.h`；源码
中不存在对 core 内部源文件、QuickJS、md4c 或 JS 载荷的直接引用。

### 阶段 3：多 GUI 验证 core SDK

- 使用同一份统一 core SDK 跑通 `apps/gpui_md_viewer` 和
  `apps/avalonia_md_viewer`；GPUI 先完成 litehtml 提取/补丁接入和主题路径
  更新，Avalonia 同步项目/程序集/主题路径；
- 为 ABI 结构尺寸、版本号、枚举常量、异步取消、字体回调、状态接口、
  缓存指纹和资产访问补充契约测试；
- 评估 GPUI/Avalonia 的 SVG 光栅化是否切换/回退到 core SDK 的可选 resvg
  组件（没有 resvg 时保留各自 QtSvg/Skia 路线）；
- 记录各 GUI 遇到的 core 侧问题，优先通过 C ABI 修复而不是在单个 GUI
  中绕过。

验收：core SDK 小版本升级不修改 Qt/GPUI/Avalonia 链接清单即可完成兼容
验证；统一归档内各平台目录均可被对应应用消费。

### 阶段 4：更新发布、源码包和文档

- 发布统一 `tar.gz` 的 core SDK（无静态库，resvg 可选）；
- 发布 `core-src`、`qt-markdown-view-src`、`full-src` 三个源码包；
- 不再单独为 GPUI/Avalonia 生成源码包；full 源码包包含 `demo/shell/`，
  core/Qt 源码包不包含 `demo/`；
- 同步更新 `arm64_focal.sh`（安装 git）、`build.yml`、`release.yml` 和
  publish 上传列表，删除旧 `*-core-sdk-*.zip` / `*-qt-src.zip` 路径；
- 更新 `docs/qt-widget.md`、`docs/architecture.md`、README、
  README.zh-CN.md、NOTICE、CHANGELOG.md、CLAUDE.md 及 release workflow；
- `qt_md_viewer` 继续保留产品安装包和 PDB。

---

## 8. 已确定与待定项

### 已确定

- core SDK 对外契约：`qlitemd::mdhtml_c` C ABI；不发布 `qlitemd::mdhtml`
  静态库和 C++ SDK 头文件；
- `qlitemd::mdhtml` 仅保留在仓库内部构建使用；
- `qlitemdConfig.cmake` 只导出 `qlitemd::mdhtml_c` 和可选
  `qlitemd::resvg`；`ratex_ffi`/`merman_ffi` 只作为运行时文件部署，不再
  导出 `qlitemd::ratex`/`qlitemd::merman` 或发布其导入库；
- C ABI 补齐 pipeline/引擎状态接口、状态初始化函数、缓存指纹接口和枚举
  数值常量；Qt 侧保持进程级共享 pipeline 单例；
- resvg 是 core SDK 公开可选组件，也是 Qt 子包的编译期可选依赖；没有
  resvg 时 Qt 侧降级到 QtSvg，并通过公开 `IsSvgBackendAvailable()` 查询；
- `qlitemd_copy_runtime(target [RESVG])` 归入 `qlitemdConfig.cmake`，
  默认按目标是否链接 `qlitemd::resvg` 自动判断是否复制 resvg 运行库；
- 主题和渲染资源由各 GUI 渲染层/应用维护，Qt 主题移入
  `src/qt_markdown_view`；
- qlitehtml/litehtml/md4c 使用源码归档 + 解压后补丁，源码来自
  `D:\software\aa-sources`；qlitehtml 归档从干净提交生成，基线为
  `180e3eb`，不得直接打包当前工作树；
- 取消 examples 目录，Avalonia 迁入 `apps/avalonia_md_viewer`，
  `qt_widget_minimal`/`minimal` 删除，由 `tests/` 中外部消费测试替代；
- `demo/shell/` 保留在仓库根，不进入 core SDK/core 源码包/Qt 源码包，
  只随完整源码包提供，`QLITEMD_BUILD_SHELL_DEMOS` 继续默认 OFF；
- core SDK 统一为单个多平台 `tar.gz`；
- 源码包按 core、qt-markdown-view、full 三层发布，GPUI/Avalonia 不单独
  发布源码包；
- 目录名确定为 `src/qt_markdown_view/`；
- 公开控件类名改为 `QtMarkdownView`，CMake target 为
  `qlitemd_qt_markdown_view` / `qlitemd::qt_markdown_view`，不保留旧类名/
  旧 target 别名；
- 产物命名采用：
  - `qlitemd-<version>-core-sdk.tar.gz`
  - `qlitemd-<version>-core-src.tar.gz`
  - `qlitemd-<version>-qt-markdown-view-src.tar.gz`
  - `qlitemd-<version>-full-src.tar.gz`

### 待定（实施时确认，括号内为推荐默认值）

- `MDHTML_ABI_VERSION` 是否保持 5（推荐保持 5：新增函数/结构不改变旧布局；
  若最终调整既有结构或要求新旧 binding 强门槛再升 6）；
- `QtMarkdownView` 公开头文件是否同步改名为 `qt_markdown_view.h/.cpp`
  （推荐改名，保持类名、target、目录一致；若保留 `markdown_view.*` 则文档
  需明确公开 include 路径）；
- qlitehtml 归档的 SHA256 和 `aa-sources/qlitehtml` 未提交 `CMakeLists.txt`
  改动的归属（推荐不带入归档；必要改动转为 `patches/qlitehtml/`）；
- 各产物是否统一附带 `.sha256`（推荐附带）；
- `tests/qt_markdown_view_consumer` 与 `tests/sdk_consumer` 的具体 CMake
  参数命名在实施时冻结；
- 旧 `qt-src.zip` / 旧 core SDK 平台 zip 发布任务的移除时间点和迁移提示方式。
