# gpui_md_viewer

`apps/qt_md_viewer` 的 Rust + GPUI 复刻版。Markdown 解析、语法高亮、公式/
Mermaid 仍由 `qlitemd_mdhtml_c` 提供；HTML 布局由 litehtml 完成；绘制直接
走 GPUI canvas，没有 WebView，也没有 Qt 运行时依赖。

## 架构

```text
Markdown file
  -> qlitemd_mdhtml_c (C ABI v5)        HTML + SVG 资产 + 大纲 + 代码块 + 统计
  -> html.rs                            主题 CSS + 资产 data URI 组装
  -> native/bridge.cpp (C++ 薄桥)        litehtml::document_container -> C ABI
  -> rust/src/bridge.rs                  GPUI canvas: paint_quad / shape_line / paint_image
  -> rust/src/main.rs                    GPUI 外壳：活动栏、侧栏、标签、工具栏、状态栏
```

## 构建

前提：MSVC x64 工具链、CMake/Ninja、Rust `1.95.0`（`rust-toolchain` 中
merman 使用的版本）。

```bat
build_core_x64.bat      :: 生成 build_core_x64/bin/qlitemd_mdhtml_c.dll 和四个依赖 DLL
build_native.bat        :: 生成 build/qlitemd_litehtml_c.dll
build_rust.bat          :: 生成 rust/target/debug/gpui_md_viewer.exe
```

运行：

```bat
run.bat sample.md
:: 或
run.bat D:\some\workspace
```

`bridge.rs` 按 `LITEHTML_BRIDGE_DLL` → `rust/../build` 查找
`qlitemd_litehtml_c.dll`；`mdhtml.rs` 按 `QLITEMD_MDHTML_DLL` →
`build_core_x64/bin` → apps/avalonia_md_viewer查找核心 DLL。

## 已复刻

- 编辑器式外壳：左侧 42px 活动栏 + 可收起侧栏 + 顶部工具栏 + 标签条 + 状态栏
- 打开文件 / 打开目录，目录内递归列出 `.md` / `.markdown`；支持命令行传入路径
- 多标签：切换、关闭；同一路径复用已有标签
- 侧栏 Documents / Outline：文件列表高亮当前文档；大纲按标题层级缩进，点击跳转锚点
- 文档渲染：标题、段落、列表、表格、代码块（含高亮/复制按钮）、引用、
  公式（RaTeX/MathJax）、Mermaid SVG、内联 SVG 资产
- 明暗主题切换：重新走 `qlitemd_mdhtml_c` 渲染并替换主题 CSS
- 滚轮滚动、链接点击（锚点、http(s)、本地文件）、代码块 `copy:` 复制到剪贴板
- 状态栏：路径、源字符数、标题/代码块/公式计数、渲染耗时

## 相对 qt_md_viewer 尚未复刻

- 文档内查找 / 工作区搜索（`qlitehtml` 的 Selection/SearchState 还没有接到
  bridge）
- 书签、阅读位置、最近文件/工作区、会话恢复
- 设置对话框、阅读外观（字号/行距/版心）、缩放、导出 HTML/PDF、打印
- 后退/前进历史、快速打开（Ctrl+P）、图片灯箱、代码块复制状态提示
- 本地相对路径图片（目前只处理 `data:image/svg+xml;base64` 资产）
- 侧栏/大纲宽度拖拽、列表与正文的键盘导航

## 工具链与已知问题

- `gpui-kit 1.0.0` 依赖的 `gpui 0.3.0` / `gpui-pre 0.3.16` 使用了当前
  stable 编不过的 `trim_prefix_suffix` 与 `drop_guard`；`rust/vendor/`
  是这两个 crate 的本地补丁，构建脚本设置 `RUSTC_BOOTSTRAP=1`。
  正式发布前应确认 GPUI Kit 推荐的工具链，或升级到 compatible 版本。
- GPUI `RenderImage` 是 premultiplied BGRA，resvg 输出 premultiplied RGBA，
  绘制 SVG 时需要交换 R/B；SVG 文本需要给 `usvg::Options.fontdb` 注册
  系统字体。
- 当前文档区域还没有滚动条指示器，只支持滚轮/大纲跳转。
