# Embedding the Qt widget

`qlitemd::qt_markdown_view` is a Qt Widgets component. It is consumed from
source so the host application owns the Qt version, compiler and
architecture. The installed SDK is only the zero-Qt `mdhtml` core.

## add_subdirectory

```cmake
set(QLITEMD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(QLITEMD_BUILD_QT_MD_VIEWER OFF CACHE BOOL "" FORCE)
set(QLITEMD_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(path/to/qlitemd)

target_link_libraries(myapp PRIVATE qlitemd::qt_markdown_view)
```

The consumer's Qt kit must be discoverable through `CMAKE_PREFIX_PATH` or
`Qt5_DIR`/`Qt6_DIR`. qlitemd infers the major version from an already
created `Qt6::Core`/`Qt5::Core` target; otherwise pass
`-DQLITEMD_QT_MAJOR=6` (or `5`).

```cpp
auto* view = new QtMarkdownView(parent);
view->LoadFile(path);
```

`QtMarkdownView` provides rendering, Mermaid/formula images, code copy links,
search, zoom, outline data, HTML/PDF export, printing and theme switching.
The document tree, bookmarks and settings window in `qt_md_viewer` are
application shell code and are not part of the widget.

## Options

| Option | Default | Meaning |
| --- | --- | --- |
| `QLITEMD_BUILD_QT_WIDGET` | `ON` | Build `qlitemd_qt_markdown_view` |
| `QLITEMD_BUILD_QT_MD_VIEWER` | top-level `ON` | Build the `qt_md_viewer` application (old name `QLITEMD_BUILD_MD_VIEWER` still accepted) |
| `QLITEMD_BUILD_TESTS` | top-level `ON` | Build the GoogleTest suites |
| `QLITEMD_INSTALL` | top-level `ON` | Generate install rules |
| `QLITEMD_QT_MAJOR` | inferred or `5` | Qt major version |

All backends are compiled in with no build-time backend switch: QuickJS
(highlight.js, MathJax, mermaid.js), RaTeX, merman, resvg and QtSvg. Use
`QtMarkdownView::SetFormulaBackend()` and `SetMermaidBackend()` to choose
auto/native/QuickJS at run time. SVG rasterization defaults to resvg; use
`QtMarkdownView::SetSvgBackend()` to switch to QtSvg at run time.

A selected native backend's DLL/SO must be next to the host executable at
runtime, or found through `PATH`/`LD_LIBRARY_PATH`. Call the CMake helper
after `add_subdirectory(qlitemd)` to copy all native runtime libraries
(resvg, ratex, merman) beside the host target:

```cmake
qlitemd_copy_runtime(my_app)
```

The helper copies the platform native libraries to
`$<TARGET_FILE_DIR:my_app>` as a POST_BUILD step. qlitemd also stages the
selected libraries under its own `bin/` directory during the build; the
host packager remains responsible for the final application layout. With
`qtsvg` and no native formula/Mermaid libraries, no native backend DLL is
required.

## Source package

Release CI produces `qlitemd-<version>-qt-src.zip`. It contains the core
and widget sources, themes/JS payloads, md4c, qlitehtml/litehtml, QuickJS,
and the Windows/Linux native backend binaries
(resvg, RaTeX and merman). It does not contain the `qt_md_viewer` application
shell. `tests/qt_markdown_view_consumer` inside the package is the reference
consumer and CI smoke test.

## Multiple instances

A process may create any number of `QtMarkdownView` instances. Each view owns
its DOM, outline, find state, navigation history, image cache and zoom; the
core pipeline and its worker lanes stay process-wide, so extra views do not
add worker threads. The persistent render cache directory is per view: a
host that opens several views should set the same cache directory on each
one (`SetRenderCacheDirectory`), otherwise formula and Mermaid hits are
split between them.

## Constraints

- qlitemd defines the vendored targets `md4c`, `qlitehtml`, `litehtml`,
  `qjs` and `qjsc`. A host that already defines the same target names
  should consume the package in an isolated subproject.
- When embedded with `add_subdirectory`, qlitemd leaves
  `CMAKE_MSVC_RUNTIME_LIBRARY` untouched so its targets follow the host's
  value (or CMake's Debug `/MDd` / Release `/MD` default); standalone builds
  still default to `/MD`.
- The widget is a static library in this source-package model; every host
  links its own copy. A shared widget DLL is a separate packaging decision.
- `QtMarkdownView` headers and the core headers are intentionally
  namespace-free, matching the rest of the project.
