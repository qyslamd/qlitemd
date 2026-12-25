# Changelog

All notable, user-visible changes are documented here. Releases before
0.5.0 are kept to one line each; see git history or that tag's GitHub
Release for details.

## Unreleased

## 0.9.3 - 2026-12-25

### Fixed

- The Windows installer now ships `qlitemd_mdhtml_c.dll`. Since 0.9.2
  `qt_md_viewer` loads the shared C ABI library at runtime, but the
  `Runtime` install component did not include it, so the 0.9.2 installer
  failed to start on a clean install. Users who installed 0.9.2 should
  upgrade to 0.9.3.
- The release workflow now verifies that the staged runtime contains
  `qt_md_viewer.exe`, `qlitemd_mdhtml_c.dll`, `ratex_ffi.dll`,
  `merman_ffi.dll` and `resvg.dll` before building the installer.

## 0.9.2 - 2026-12-21

### Added

- Core C ABI now exposes `mdhtml_pipeline_status` / `mdhtml_service_status_init`
  for per-lane worker, queue and engine status, `mdhtml_build_fingerprint` for
  persistent cache invalidation, and stable numeric constants for block, asset,
  Mermaid diagram, admonition and inline-flag values.
- resvg is an optional public core SDK component with `qlitemd::resvg` and
  `include/qlitemd/resvg.h`; the Qt sub-package can disable it at configure time
  (`QLITEMD_QT_ENABLE_RESVG`) and falls back to QtSvg.
- Layered source packages: `core-src`, `qt-markdown-view-src` and `full-src`
  tarballs, plus a single multi-platform `qlitemd-<version>-core-sdk.tar.gz`.
- `qlitemd_copy_runtime(target [RESVG|NO_RESVG])` is exported from the core SDK
  CMake package; Linux `qlitemd_mdhtml_c` uses an `$ORIGIN` install rpath.
- `qlitemd-qt-markdown-view` sub-package has an independent CMake entry,
  movable theme resources and `tests/qt_markdown_view_consumer` smoke fixture.
- `tests/sdk_consumer` validates an installed core SDK without tree targets.

### Changed

- **Breaking:** the Qt module moved to `src/qt_markdown_view`, public class
  `MarkdownView` became `QtMarkdownView`, and the CMake target became
  `qlitemd_qt_markdown_view` / `qlitemd::qt_markdown_view` (no legacy alias).
- The Qt module now consumes only the core C ABI (`mdhtml_c.h`); legacy
  QuickJS/highlight, formula and Mermaid renderers, `render_service` and
  bytecode generation were removed from the Qt layer.
- Themes moved into the Qt sub-package and each GUI app owns its theme copies.
- litehtml/md4c/qlitehtml are extracted from pinned source archives and patched
  during configure; upstream archives replace checked-in source trees.
- Avalonia validation harness moved to `apps/avalonia_md_viewer`; examples
  directory was removed.
- Release workflow publishes one unified core SDK tar.gz and layered source
  packages; `tests/sdk_consumer` and `tests/qt_markdown_view_consumer` replace
  the old examples.

### Removed

- `examples/minimal`, `examples/qt_widget_minimal`, `examples/avalonia_mdhtml`,
  and the old per-platform core SDK zip / `qt-src.zip` release artifacts.
- `qlitemd::mdhtml` static library, C++ core headers and backend import
  libraries from the installed core SDK.

## 0.9.1 - 2026-12-21

### Added

- `apps/gpui_md_viewer`: a Rust + GPUI viewer that reuses
  `qlitemd_mdhtml_c` for Markdown rendering, litehtml for layout and GPUI
  canvas for painting, with no WebView or Qt runtime.
- Prebuilt Linux arm64 RaTeX, merman and resvg libraries, plus the
  `rust-ffi-arm64` workflow that builds them on Ubuntu 20.04.6 LTS.
- Release workflow now publishes non-Qt core SDK archives for Windows
  x86/x64 and Linux x64/arm64 in addition to the Qt source package and
  Windows installer. Linux SDKs are built in an Ubuntu 20.04 container.
- `qt_md_viewer` About dialog includes a clickable GitHub project link.

### Changed

- `qt_md_viewer` title bar menu sits next to the theme button, and the
  title bar app icon is hidden while taskbar/Alt-Tab icons remain.
- The top toolbar is a plain `QWidget` instead of `QToolBar`.
- Sidebar hidden state uses an overlay drawer on feature-button clicks;
  sidebar visibility and layout persistence was fixed.
- All rendering backends (QuickJS, RaTeX, merman, resvg, QtSvg) are always
  compiled in. `QLITEMD_SVG_BACKEND` was removed, and the SVG rasterizer
  can be switched between resvg (default) and QtSvg at run time.

### Removed

- `qt_md_observatory` application, tests and planning document.

## 0.9.0 - 2026-11-27

### Added

- The document bar carries an export menu (HTML, PDF). Both actions stay in
  the File menu and the command palette; the button shares the same
  `QAction`s and yields first on narrow windows (hidden below 900 px).
- Settings now has a General page with `Reset Layout` and
  `Reset Preferences`. Resetting preferences keeps documents, bookmarks,
  recent files and reading positions.
- First launch without `qt_md_viewer.ini` uses a centered 1240x820 window
  and proportional three-column defaults; saved layouts always win.

### Changed

- `qt_md_viewer` uses an editor-style shell: the activity bar and sidebar
  reach the window's top edge, the Fluent title bar covers only the right
  column, and a top-left button (Ctrl+B) collapses the sidebar. The
  tab strip and document toolbar start at the sidebar edge.

### Fixed

- Restoring a session before the nested layout was shown could render the
  placeholder at a degenerate viewport and crash litehtml. The window is
  shown first, and splitter sizes are re-applied once on first show.

### Removed

- The standalone "New Tab" command: the File menu entry, the `Ctrl+T`
  shortcut and the tab strip context menu item are gone. Opening a file
  still creates a tab, and `Ctrl+O` remains the entry point.

## 0.8.0 - 2026-11-24

### Added

- A 42 px activity bar (matching the title bar height) on the left replaces the dock layout: documents,
  workspace search, bookmarks and render status share one side panel;
  clicking the active icon collapses or reopens it. View, panel and
  outline visibility are persisted (`sidebar_view`, `sidebar_visible`,
  `outline_visible`); `Ctrl+Shift+E/F/B/R` switch views and
  `Ctrl+Shift+O` toggles the outline.
- The side panel, content and outline live in a `QSplitter`; the
  activity bar stays fixed while the sidebar and outline widths can be
  dragged and are persisted (`sidebar_width`, `outline_width`).

### Changed

- The settings gear moved to the bottom of the activity bar; the document
  bar and welcome bar no longer carry their own copies.
- Search progress, hit count and the cancel button now sit in the line
  under the search box. The sidebar footer is gone, so the document tree
  and the page share the same bottom edge.

### Removed

- `QDockWidget`-based layout, its saved state and the dock entries in the
  View menu.

## 0.7.0 - 2026-11-24

### Added

- The document bar became a real `QToolBar` across the top of the window,
  above both docks, with a dedicated welcome bar (icon, workspace name,
  quick open).
- Search is split by scope: `Ctrl+F` finds within the current document
  (incremental, Enter/Shift+Enter, wrap hints); workspace search lives in
  the sidebar Search view behind `Ctrl+Shift+F` and starts disabled
  without a workspace.

### Changed

- Tabs are 38 px tall with a 4 px gap above them; the title bar grew to
  42 px. The trailing "+" button was removed.
- The window can shrink to 600 px (dock and welcome-card minimum widths
  reduced).
- The settings glyph became a gear; the welcome tab uses the colored app
  icon.

### Fixed

- The reader-appearance popup was constructed again after the P5 shell
  rework had left the button without a target.
- The very first welcome screen showed the document bar instead of the
  welcome bar.

## 0.6.0 - 2026-11-24

### Added

- Multi-tab viewer: every tab owns its history, scroll position, zoom,
  outline and bookmark state; the welcome tab is permanent at index 0;
  tabs reorder by dragging and `Ctrl+Tab` cycles them; the session stores
  `open_tabs + active`.
- Opening conventions: a plain click replaces the current tab,
  `Ctrl+click` or the middle button opens a new one; files outside the
  workspace no longer re-root it.
- The render-settings dock became a modeless dialog with a category list,
  stacked pages, cards and immediate apply-to-all-tabs.

### Changed

- The shell follows the three-tier layout: title bar with menu, tabs and
  window buttons; 32 px document bar; 26 px status bar; the path appears
  once.
- Tab appearance and metrics: 220x30 preferred / 36x26 minimum, rounded
  corners that flare on selection, hover overlay, loading spinner,
  hidden close buttons on narrow tabs, reload and reopen-closed-tab
  context actions.

### Fixed

- Closing a tab while its panels were still attached, session restore
  overwriting the remembered tabs, and secondary windows persisting the
  shared session.

## 0.5.0 - 2026-11-23

### Added

- File menu and quick-open gained "卸载工作区": it saves the reading
  position, clears the workspace and returns to the welcome page; recent
  files, bookmarks and positions survive and the next start does not
  restore the old workspace.

### Changed

- Theme-dependent SVG icons were split into light and dark sets;
  semantic icons stay single-set.
- `MarkdownView::ClearDocument()` and `NavigationHistory::Clear()` are
  public for hosts that unload a document.

## 0.4.0 - 2026-11-20

Syntax highlighting returned to highlight.js in QuickJS, dropping the
vendored tree-sitter core and 12 grammars; binaries roughly halved.

## 0.3.1 - 2026-11-20

Focus mode removed; the executable embeds its application icon.

## 0.3.0 - 2026-11-19

The viewer moved to `apps/qt_md_viewer` with multi-window support, its own
qrc icon set and the bundled MiSans font; fixed inverted caption-button
icons and the menu chevron overlap.

## 0.2.1 - 2026-10-29

The Qt source package ships merman so `add_subdirectory` consumers keep the
full Mermaid engine selection.

## 0.2.0 - 2026-10-29

Formula and Mermaid engines switch at runtime (native RaTeX/merman first,
QuickJS fallback) through `MdRenderOptions`.

## 0.1.0 - 2026-10-28

`add_subdirectory`-friendly widget layer, footnotes and selectable
admonition modes, a shared C ABI and the Avalonia validation harness.

## 0.0.3 - 2026-10-24

Reading experience: quick-open palette, reader-appearance popup, welcome
page, image lightbox, document-set tree, bookmarks and full-text search.

## 0.0.2 - 2026-10-23

Native prebuilt RaTeX/merman/resvg backends and the `RenderedImage`
pipeline (no base64 on the GUI thread).

## 0.0.1 - 2026-10-21

First public release: `MarkdownView`, QuickJS highlighting/formulas/Mermaid,
light and dark themes, outline, find, zoom, render cache, HTML/PDF export.
