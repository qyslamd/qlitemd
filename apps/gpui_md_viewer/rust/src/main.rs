//! gpui_md_viewer: Rust/GPUI reimplementation of qt_md_viewer's core reader.
//!
//! Markdown -> HTML + assets comes from qlitemd_mdhtml_c; HTML layout comes
//! from litehtml (native/bridge.cpp); painting is done directly with GPUI
//! canvas primitives (no WebView).

mod bridge;
mod html;
mod mdhtml;

use std::cell::RefCell;
use std::ffi::c_int;
use std::path::{Path, PathBuf};
use std::rc::Rc;

use gpui_kit::*;

use bridge::{paint_commands, DocState, LpRect};
use mdhtml::{CodeBlock, MdHtml, OutlineItem, RenderStats};

#[derive(Clone, Copy, PartialEq, Eq)]
enum SidebarView {
    Files,
    Outline,
}

#[derive(Clone, Copy)]
struct Theme {
    bg: Hsla,
    panel: Hsla,
    border: Hsla,
    text: Hsla,
    muted: Hsla,
    accent: Hsla,
    hover: Hsla,
    doc_bg: Hsla,
}

impl Theme {
    fn for_dark(dark: bool) -> Self {
        if dark {
            Self {
                bg: rgba(0x1e1f22ff).into(),
                panel: rgba(0x25272bff).into(),
                border: rgba(0x3a3d42ff).into(),
                text: rgba(0xe6edf3ff).into(),
                muted: rgba(0x9aa4b2ff).into(),
                accent: rgba(0x4da3ffff).into(),
                hover: rgba(0x30343aff).into(),
                doc_bg: rgba(0x0d1117ff).into(),
            }
        } else {
            Self {
                bg: rgba(0xffffffff).into(),
                panel: rgba(0xf3f5f8ff).into(),
                border: rgba(0xd8dee4ff).into(),
                text: rgba(0x1a1c1fff).into(),
                muted: rgba(0x6b7280ff).into(),
                accent: rgba(0x0067c0ff).into(),
                hover: rgba(0xe8edf3ff).into(),
                doc_bg: rgba(0xffffffff).into(),
            }
        }
    }
}

struct Tab {
    path: PathBuf,
    title: String,
    markdown: String,
    outline: Vec<OutlineItem>,
    code_blocks: Vec<CodeBlock>,
    doc: Rc<RefCell<DocState>>,
    scroll_y: f32,
    dark: bool,
    prototype_style: bool,
    stats: RenderStats,
}

fn display_path(path: &Path) -> String {
    let text = path.to_string_lossy().into_owned();
    text.strip_prefix(r"\\?\").unwrap_or(&text).to_string()
}

fn tab_title(path: &Path) -> String {
    path.file_name()
        .map(|s| s.to_string_lossy().into_owned())
        .unwrap_or_else(|| path.to_string_lossy().into_owned())
}

fn build_tab(
    md: &MdHtml,
    path: &Path,
    markdown: String,
    dark: bool,
    prototype_style: bool,
) -> Result<Tab, String> {
    let result = md.render(&markdown, dark)?;
    let page = html::assemble(&result, dark, prototype_style);
    let doc = Rc::new(RefCell::new(DocState::new(
        page,
        html::base_url_for(path),
    )));
    Ok(Tab {
        path: path.to_path_buf(),
        title: tab_title(path),
        markdown,
        outline: result.outline,
        code_blocks: result.code_blocks,
        doc,
        scroll_y: 0.0,
        dark,
        prototype_style,
        stats: result.stats,
    })
}

fn collect_markdown_files(dir: &Path, out: &mut Vec<PathBuf>, depth: usize) {
    if depth > 8 || out.len() > 4000 {
        return;
    }
    let Ok(entries) = std::fs::read_dir(dir) else {
        return;
    };
    let mut items: Vec<PathBuf> = entries.filter_map(|e| e.ok().map(|e| e.path())).collect();
    items.sort();
    for path in items {
        if path.is_dir() {
            let name = path.file_name().and_then(|n| n.to_str()).unwrap_or("");
            if name.starts_with('.') || name == "target" || name == "node_modules" {
                continue;
            }
            collect_markdown_files(&path, out, depth + 1);
        } else {
            let ext = path
                .extension()
                .and_then(|e| e.to_str())
                .unwrap_or("")
                .to_ascii_lowercase();
            if ext == "md" || ext == "markdown" {
                out.push(path);
            }
        }
    }
}

struct ViewerApp {
    md: Option<MdHtml>,
    md_error: Option<String>,
    tabs: Vec<Tab>,
    active: usize,
    root_dir: Option<PathBuf>,
    files: Vec<PathBuf>,
    sidebar_view: SidebarView,
    sidebar_visible: bool,
    dark: bool,
    prototype_style: bool,
    error: Option<String>,
    canvas_bounds: Rc<RefCell<Option<Bounds<Pixels>>>>,
}

impl ViewerApp {
    fn new(cx: &mut Context<Self>, initial: Option<PathBuf>) -> Self {
        let (md, md_error) = match MdHtml::new() {
            Ok(md) => (Some(md), None),
            Err(err) => (None, Some(err)),
        };
        let mut app = Self {
            md,
            md_error,
            tabs: Vec::new(),
            active: 0,
            root_dir: None,
            files: Vec::new(),
            sidebar_view: SidebarView::Files,
            sidebar_visible: true,
            dark: false,
            prototype_style: false,
            error: None,
            canvas_bounds: Rc::new(RefCell::new(None)),
        };
        if let Some(path) = initial {
            if path.is_dir() {
                app.set_root_dir(path, cx);
            } else {
                app.open_file(path, false, cx);
            }
        }
        app
    }

    fn set_root_dir(&mut self, dir: PathBuf, cx: &mut Context<Self>) {
        let abs = dir.canonicalize().unwrap_or(dir);
        let mut files = Vec::new();
        collect_markdown_files(&abs, &mut files, 0);
        self.root_dir = Some(abs);
        self.files = files;
        self.sidebar_view = SidebarView::Files;
        self.sidebar_visible = true;
        self.error = None;
        cx.notify();
    }

    fn open_path(&mut self, path: PathBuf, cx: &mut Context<Self>) {
        if path.is_dir() {
            self.set_root_dir(path, cx);
        } else {
            self.open_file(path, false, cx);
        }
    }

    fn ensure_root_for_file(&mut self, path: &Path) {
        let needs_root = match &self.root_dir {
            Some(root) => !path.starts_with(root),
            None => true,
        };
        if !needs_root {
            return;
        }
        if let Some(parent) = path.parent() {
            let root = parent.canonicalize().unwrap_or_else(|_| parent.to_path_buf());
            let mut files = Vec::new();
            collect_markdown_files(&root, &mut files, 0);
            self.root_dir = Some(root);
            self.files = files;
        }
    }

    fn open_file(&mut self, path: PathBuf, focus_existing: bool, cx: &mut Context<Self>) {
        let abs = path.canonicalize().unwrap_or(path);
        if focus_existing {
            if let Some(index) = self.tabs.iter().position(|tab| tab.path == abs) {
                self.active = index;
                cx.notify();
                return;
            }
        }
        let markdown = match std::fs::read_to_string(&abs) {
            Ok(text) => text,
            Err(err) => {
                self.error = Some(format!("{}: {err}", display_path(&abs)));
                cx.notify();
                return;
            }
        };
        self.ensure_root_for_file(&abs);
        let built = match self.md.as_ref() {
            Some(md) => build_tab(md, &abs, markdown, self.dark, self.prototype_style),
            None => Err(self
                .md_error
                .clone()
                .unwrap_or_else(|| "qlitemd_mdhtml_c is unavailable".to_string())),
        };
        match built {
            Ok(tab) => {
                if let Some(index) = self.tabs.iter().position(|t| t.path == abs) {
                    self.tabs[index] = tab;
                    self.active = index;
                } else {
                    self.tabs.push(tab);
                    self.active = self.tabs.len() - 1;
                }
                self.error = None;
            }
            Err(err) => {
                self.error = Some(format!("{}: {err}", display_path(&abs)));
            }
        }
        cx.notify();
    }

    fn activate_tab(&mut self, index: usize, cx: &mut Context<Self>) {
        if index < self.tabs.len() {
            self.active = index;
            cx.notify();
        }
    }

    fn close_tab(&mut self, index: usize, cx: &mut Context<Self>) {
        if index >= self.tabs.len() {
            return;
        }
        self.tabs.remove(index);
        if self.tabs.is_empty() {
            self.active = 0;
        } else if self.active >= self.tabs.len() {
            self.active = self.tabs.len() - 1;
        } else if index < self.active {
            self.active -= 1;
        }
        cx.notify();
    }

    fn on_open_file(&mut self, _: &ClickEvent, _: &mut Window, cx: &mut Context<Self>) {
        if let Some(path) = rfd::FileDialog::new()
            .add_filter("Markdown", &["md", "markdown", "txt"])
            .pick_file()
        {
            self.open_file(path, false, cx);
        }
    }

    fn on_open_folder(&mut self, _: &ClickEvent, _: &mut Window, cx: &mut Context<Self>) {
        if let Some(dir) = rfd::FileDialog::new().pick_folder() {
            self.set_root_dir(dir, cx);
        }
    }

    fn on_toggle_theme(&mut self, _: &ClickEvent, _: &mut Window, cx: &mut Context<Self>) {
        self.dark = !self.dark;
        let dark = self.dark;
        let prototype_style = self.prototype_style;
        if let Some(md) = self.md.as_ref() {
            let mut rebuilt = Vec::new();
            for tab in &self.tabs {
                let result = build_tab(md, &tab.path, tab.markdown.clone(), dark, prototype_style);
                rebuilt.push((tab.path.clone(), result));
            }
            for (path, result) in rebuilt {
                match result {
                    Ok(new_tab) => {
                        if let Some(tab) = self.tabs.iter_mut().find(|t| t.path == path) {
                            *tab = new_tab;
                        }
                    }
                    Err(err) => {
                        self.error = Some(err);
                    }
                }
            }
        }
        cx.notify();
    }

    fn on_toggle_sidebar(&mut self, _: &ClickEvent, _: &mut Window, cx: &mut Context<Self>) {
        self.sidebar_visible = !self.sidebar_visible;
        cx.notify();
    }

    fn on_activity_click(
        &mut self,
        view: SidebarView,
        cx: &mut Context<Self>,
    ) {
        if self.sidebar_visible && self.sidebar_view == view {
            self.sidebar_visible = false;
        } else {
            self.sidebar_visible = true;
            self.sidebar_view = view;
        }
        cx.notify();
    }

    fn on_scroll(&mut self, event: &ScrollEvent, _: &mut Window, cx: &mut Context<Self>) {
        let delta_y = match event.delta {
            ScrollDelta::Pixels(point) => point.y.as_f32(),
            ScrollDelta::Lines(point) => point.y * 40.0,
        };
        let viewport_h = self
            .canvas_bounds
            .borrow()
            .map(|bounds| bounds.size.height.as_f32())
            .unwrap_or(0.0);
        if let Some(tab) = self.tabs.get_mut(self.active) {
            let doc_h = tab.doc.borrow().height() as f32;
            let max_scroll = (doc_h - viewport_h).max(0.0);
            tab.scroll_y = (tab.scroll_y - delta_y).clamp(0.0, max_scroll);
        }
        cx.notify();
    }

    fn active_canvas_origin(&self) -> Option<Bounds<Pixels>> {
        *self.canvas_bounds.borrow()
    }

    fn on_mouse_down(&mut self, event: &MouseDownEvent, _: &mut Window, _: &mut Context<Self>) {
        let Some(bounds) = self.active_canvas_origin() else {
            return;
        };
        let local_x = (event.position.x - bounds.origin.x).as_f32() as c_int;
        let local_y = (event.position.y - bounds.origin.y).as_f32() as c_int;
        let Some(tab) = self.tabs.get(self.active) else {
            return;
        };
        let doc_y = local_y + tab.scroll_y.round() as c_int;
        tab.doc.borrow_mut().mouse_down(local_x, doc_y, local_x, local_y);
    }

    fn on_mouse_move(&mut self, event: &MouseMoveEvent, _: &mut Window, _: &mut Context<Self>) {
        let Some(bounds) = self.active_canvas_origin() else {
            return;
        };
        let local_x = (event.position.x - bounds.origin.x).as_f32() as c_int;
        let local_y = (event.position.y - bounds.origin.y).as_f32() as c_int;
        let Some(tab) = self.tabs.get(self.active) else {
            return;
        };
        let doc_y = local_y + tab.scroll_y.round() as c_int;
        tab.doc.borrow_mut().mouse_move(local_x, doc_y, local_x, local_y);
    }

    fn on_mouse_up(&mut self, event: &MouseUpEvent, _: &mut Window, cx: &mut Context<Self>) {
        let Some(bounds) = self.active_canvas_origin() else {
            return;
        };
        let local_x = (event.position.x - bounds.origin.x).as_f32() as c_int;
        let local_y = (event.position.y - bounds.origin.y).as_f32() as c_int;
        let Some(tab) = self.tabs.get(self.active) else {
            return;
        };
        let doc_y = local_y + tab.scroll_y.round() as c_int;
        let (anchor_click, link) = {
            let mut doc = tab.doc.borrow_mut();
            doc.mouse_up(local_x, doc_y, local_x, local_y);
            let anchor = doc.take_anchor_click();
            let link = doc.link_at(local_x, doc_y, local_x, local_y);
            (anchor, link)
        };
        if let Some(url) = anchor_click.or(link) {
            self.handle_link(url, cx);
        }
    }

    fn handle_link(&mut self, url: String, cx: &mut Context<Self>) {
        if let Some(block_id) = url.strip_prefix("copy:") {
            let code = self
                .tabs
                .get(self.active)
                .and_then(|tab| tab.code_blocks.iter().find(|b| b.id == block_id))
                .map(|b| b.code.clone());
            if let Some(code) = code {
                cx.write_to_clipboard(ClipboardItem::new_string(code));
                self.error = None;
            }
            return;
        }
        if let Some(anchor) = url.strip_prefix('#') {
            self.scroll_to_anchor(anchor, cx);
            return;
        }
        if url.starts_with("http://") || url.starts_with("https://") {
            let _ = open::that(url);
            return;
        }
        let Some(tab) = self.tabs.get(self.active) else {
            return;
        };
        let base = tab.path.parent().map(|p| p.to_path_buf());
        if let (Some(base), Some(rest)) = (base, url.strip_prefix("file:///")) {
            let decoded = rest.replace("%20", " ");
            let candidate = PathBuf::from(decoded);
            let resolved = if candidate.is_absolute() {
                candidate
            } else {
                base.join(candidate)
            };
            if resolved.exists() {
                if resolved.is_dir() {
                    self.set_root_dir(resolved, cx);
                } else {
                    self.open_file(resolved, true, cx);
                }
            }
        }
    }

    fn scroll_to_anchor(&mut self, anchor: &str, cx: &mut Context<Self>) {
        let Some(tab) = self.tabs.get_mut(self.active) else {
            return;
        };
        let y = tab.doc.borrow().anchor_y(anchor);
        if y >= 0 {
            tab.scroll_y = (y as f32 - 16.0).max(0.0);
            cx.notify();
        }
    }

    fn on_outline_click(
        &mut self,
        id: String,
        anchor: String,
        _: &ClickEvent,
        cx: &mut Context<Self>,
    ) {
        let key = if id.is_empty() { anchor } else { id };
        if key.is_empty() {
            return;
        }
        self.scroll_to_anchor(&key, cx);
    }

    fn render_activity_bar(&self, cx: &mut Context<Self>, theme: Theme) -> impl IntoElement {
        let mut bar = div()
            .id("activity-bar")
            .w(px(42.))
            .h_full()
            .flex()
            .flex_col()
            .items_center()
            .py(px(8.))
            .gap(px(4.))
            .bg(theme.panel);
        let items = [
            (SidebarView::Files, "▤", "activity-files"),
            (SidebarView::Outline, "≡", "activity-outline"),
        ];
        for (view, label, id) in items {
            let selected = self.sidebar_visible && self.sidebar_view == view;
            bar = bar.child(
                div()
                    .id(id)
                    .w(px(34.))
                    .h(px(34.))
                    .flex()
                    .items_center()
                    .justify_center()
                    .rounded(px(6.))
                    .bg(if selected { theme.hover } else { theme.panel })
                    .text_color(if selected { theme.accent } else { theme.text })
                    .cursor_pointer()
                    .on_click(cx.listener(move |this, _: &ClickEvent, _: &mut Window, cx| {
                        this.on_activity_click(view, cx);
                    }))
                    .child(label),
            );
        }
        bar = bar.child(div().flex_1());
        bar = bar.child(
            div()
                .id("activity-theme")
                .w(px(34.))
                .h(px(34.))
                .flex()
                .items_center()
                .justify_center()
                .rounded(px(6.))
                .text_color(theme.muted)
                .cursor_pointer()
                .on_click(cx.listener(Self::on_toggle_theme))
                .child(if self.dark { "☀" } else { "☾" }),
        );
        bar
    }

    fn render_sidebar(&self, cx: &mut Context<Self>, theme: Theme) -> impl IntoElement {
        let title = match self.sidebar_view {
            SidebarView::Files => "Documents",
            SidebarView::Outline => "Outline",
        };
        let mut panel = div()
            .id("sidebar")
            .w(px(280.))
            .h_full()
            .flex()
            .flex_col()
            .bg(theme.panel)
            .text_color(theme.text);
        panel = panel.child(
            div()
                .h(px(40.))
                .px(px(12.))
                .flex()
                .items_center()
                .text_size(px(13.))
                .font_weight(FontWeight::SEMIBOLD)
                .child(title),
        );
        match self.sidebar_view {
            SidebarView::Files => {
                let mut list = div()
                    .id("files-list")
                    .flex_1()
                    .overflow_y_scroll()
                    .flex()
                    .flex_col()
                    .py(px(4.));
                if self.files.is_empty() {
                    list = list.child(
                        div()
                            .px(px(12.))
                            .py(px(6.))
                            .text_size(px(12.))
                            .text_color(theme.muted)
                            .child("Open a folder to list Markdown files"),
                    );
                }
                let root = self.root_dir.clone();
                for path in &self.files {
                    let label = root
                        .as_ref()
                        .and_then(|root| path.strip_prefix(root).ok())
                        .map(|p| p.to_string_lossy().into_owned())
                        .unwrap_or_else(|| tab_title(path));
                    let active = self
                        .tabs
                        .get(self.active)
                        .map(|tab| tab.path == *path)
                        .unwrap_or(false);
                    let path_click = path.clone();
                    list = list.child(
                        div()
                            .id(SharedString::from(format!("file-{}", path.display())))
                            .px(px(12.))
                            .py(px(5.))
                            .text_size(px(12.5))
                            .truncate()
                            .text_color(if active { theme.accent } else { theme.text })
                            .cursor_pointer()
                            .on_click(cx.listener(
                                move |this, _: &ClickEvent, _: &mut Window, cx| {
                                    this.open_file(path_click.clone(), true, cx);
                                },
                            ))
                            .child(label),
                    );
                }
                panel = panel.child(list);
            }
            SidebarView::Outline => {
                let mut list = div()
                    .id("outline-list")
                    .flex_1()
                    .overflow_y_scroll()
                    .flex()
                    .flex_col()
                    .py(px(4.));
                let outline: Vec<OutlineItem> = self
                    .tabs
                    .get(self.active)
                    .map(|tab| tab.outline.clone())
                    .unwrap_or_default();
                if outline.is_empty() {
                    list = list.child(
                        div()
                            .px(px(12.))
                            .py(px(6.))
                            .text_size(px(12.))
                            .text_color(theme.muted)
                            .child("No headings"),
                    );
                }
                for item in outline {
                    let indent = ((item.level - 1).max(0) as f32) * 12.0 + 10.0;
                    let id = item.id.clone();
                    let anchor = item.anchor.clone();
                    list = list.child(
                        div()
                            .id(SharedString::from(format!("outline-{}", item.id)))
                            .pl(px(indent))
                            .pr(px(10.))
                            .py(px(4.))
                            .text_size(px(12.5))
                            .truncate()
                            .cursor_pointer()
                            .hover(|style| style.bg(theme.hover))
                            .on_click(cx.listener(
                                move |this,
                                      event: &ClickEvent,
                                      _: &mut Window,
                                      cx: &mut Context<Self>| {
                                    this.on_outline_click(
                                        id.clone(),
                                        anchor.clone(),
                                        event,
                                        cx,
                                    );
                                },
                            ))
                            .child(item.text),
                    );
                }
                panel = panel.child(list);
            }
        }
        panel
    }

    fn render_top_bar(&self, cx: &mut Context<Self>, theme: Theme) -> impl IntoElement {
        let button = |id: &'static str, label: &'static str| {
            div()
                .id(id)
                .px(px(10.))
                .h(px(28.))
                .flex()
                .items_center()
                .rounded(px(6.))
                .bg(theme.hover)
                .text_size(px(12.5))
                .cursor_pointer()
                .child(label)
        };
        div()
            .id("top-bar")
            .h(px(44.))
            .flex()
            .items_center()
            .gap(px(8.))
            .px(px(12.))
            .bg(theme.panel)
            .border_b(px(1.))
            .border_color(theme.border)
            .child(
                div()
                    .text_size(px(14.))
                    .font_weight(FontWeight::SEMIBOLD)
                    .child("gpui_md_viewer"),
            )
            .child(
                div()
                    .text_size(px(12.))
                    .text_color(theme.muted)
                    .child(self.md_error.clone().unwrap_or_default()),
            )
            .child(div().flex_1())
            .child(
                button("open-file", "Open File")
                    .on_click(cx.listener(Self::on_open_file)),
            )
            .child(
                button("open-folder", "Open Folder")
                    .on_click(cx.listener(Self::on_open_folder)),
            )
            .child(
                button("toggle-sidebar", "Sidebar")
                    .on_click(cx.listener(Self::on_toggle_sidebar)),
            )
            .child(
                button("toggle-theme", if self.dark { "Light" } else { "Dark" })
                    .on_click(cx.listener(Self::on_toggle_theme)),
            )
    }

    fn render_tab_bar(&self, cx: &mut Context<Self>, theme: Theme) -> impl IntoElement {
        let mut bar = div()
            .id("tab-bar")
            .h(px(36.))
            .flex()
            .items_center()
            .gap(px(1.))
            .px(px(6.))
            .bg(theme.panel)
            .border_b(px(1.))
            .border_color(theme.border);
        for (index, tab) in self.tabs.iter().enumerate() {
            let active = index == self.active;
            let close_index = index;
            bar = bar.child(
                div()
                    .id(SharedString::from(format!("tab-{}", tab.path.display())))
                    .h(px(30.))
                    .px(px(10.))
                    .flex()
                    .items_center()
                    .gap(px(6.))
                    .rounded(px(6.))
                    .bg(if active { theme.bg } else { theme.panel })
                    .text_color(if active { theme.text } else { theme.muted })
                    .text_size(px(12.5))
                    .cursor_pointer()
                    .on_click(cx.listener(
                        move |this, _: &ClickEvent, _: &mut Window, cx| {
                            this.activate_tab(index, cx);
                        },
                    ))
                    .child(tab.title.clone())
                    .child(
                        div()
                            .id(SharedString::from(format!(
                                "tab-close-{}",
                                tab.path.display()
                            )))
                            .w(px(18.))
                            .h(px(18.))
                            .flex()
                            .items_center()
                            .justify_center()
                            .rounded(px(4.))
                            .cursor_pointer()
                            .on_click(cx.listener(
                                move |this, _: &ClickEvent, _: &mut Window, cx| {
                                    this.close_tab(close_index, cx);
                                },
                            ))
                            .child("×"),
                    ),
            );
        }
        bar
    }

    fn render_content(&mut self, cx: &mut Context<Self>, theme: Theme) -> impl IntoElement {
        if self.tabs.is_empty() {
            let mut welcome = div()
                .id("welcome")
                .flex_1()
                .flex()
                .flex_col()
                .items_center()
                .justify_center()
                .gap(px(10.))
                .bg(theme.bg)
                .text_color(theme.text);
            welcome = welcome.child(
                div()
                    .text_size(px(26.))
                    .font_weight(FontWeight::BOLD)
                    .child("gpui_md_viewer"),
            );
            welcome = welcome.child(
                div()
                    .text_size(px(13.))
                    .text_color(theme.muted)
                    .child("Rust + GPUI + litehtml 复刻的 Markdown 查看器"),
            );
            if let Some(err) = &self.error {
                welcome = welcome.child(
                    div()
                        .max_w(px(720.))
                        .p(px(10.))
                        .text_size(px(12.))
                        .text_color(rgba(0xcf222eff))
                        .child(err.clone()),
                );
            }
            if let Some(err) = &self.md_error {
                welcome = welcome.child(
                    div()
                        .max_w(px(720.))
                        .text_size(px(12.))
                        .text_color(rgba(0xcf222eff))
                        .child(format!("qlitemd_mdhtml_c: {err}")),
                );
            }
            welcome = welcome.child(
                div()
                    .id("welcome-open-file")
                    .px(px(14.))
                    .h(px(32.))
                    .flex()
                    .items_center()
                    .rounded(px(8.))
                    .bg(theme.accent)
                    .text_color(rgba(0xffffffff))
                    .cursor_pointer()
                    .on_click(cx.listener(Self::on_open_file))
                    .child("Open File"),
            );
            welcome = welcome.child(
                div()
                    .id("welcome-open-folder")
                    .px(px(14.))
                    .h(px(32.))
                    .flex()
                    .items_center()
                    .rounded(px(8.))
                    .bg(theme.hover)
                    .cursor_pointer()
                    .on_click(cx.listener(Self::on_open_folder))
                    .child("Open Folder"),
            );
            return welcome;
        }
        let tab = &self.tabs[self.active];
        let doc_pre = tab.doc.clone();
        let doc_paint = tab.doc.clone();
        let scroll = tab.scroll_y;
        let canvas_bounds = self.canvas_bounds.clone();
        div()
            .id("doc-viewport")
            .flex_1()
            .relative()
            .overflow_hidden()
            .bg(theme.doc_bg)
            .on_scroll(cx.listener(Self::on_scroll))
            .on_mouse_down(MouseButton::Left, cx.listener(Self::on_mouse_down))
            .on_mouse_up(MouseButton::Left, cx.listener(Self::on_mouse_up))
            .on_mouse_move(cx.listener(Self::on_mouse_move))
            .child(
                canvas(
                    move |bounds, window, _cx| {
                        *canvas_bounds.borrow_mut() = Some(bounds);
                        let mut doc = doc_pre.borrow_mut();
                        doc.ensure(
                            bounds.size.width.round().as_f32() as c_int,
                            bounds.size.height.round().as_f32() as c_int,
                            window,
                        );
                        bounds
                    },
                    move |bounds, _state, window, cx| {
                        let viewport = LpRect {
                            x: 0,
                            y: 0,
                            width: bounds.size.width.round().as_f32() as c_int,
                            height: bounds.size.height.round().as_f32() as c_int,
                        };
                        let cmds = {
                            let mut doc = doc_paint.borrow_mut();
                            doc.draw(scroll.round() as c_int, viewport)
                        };
                        paint_commands(cmds, bounds, window, cx);
                    },
                )
                .size_full(),
            )
    }

    fn render_status_bar(&self, theme: Theme) -> impl IntoElement {
        let mut status = div()
            .h(px(24.))
            .flex()
            .items_center()
            .gap(px(12.))
            .px(px(12.))
            .bg(theme.panel)
            .border_t(px(1.))
            .border_color(theme.border)
            .text_size(px(11.5))
            .text_color(theme.muted);
        if let Some(tab) = self.tabs.get(self.active) {
            status = status.child(display_path(&tab.path));
            status = status.child(format!(
                "{} 字 · {} 标题 · {} 代码块 · {} 公式 · {} ms",
                tab.stats.source_chars,
                tab.stats.headings,
                tab.stats.code_blocks,
                tab.stats.formulas,
                tab.stats.total_ms
            ));
        } else if let Some(err) = &self.error {
            status = status.child(err.clone());
        } else {
            status = status.child("Ready");
        }
        status
    }
}

impl Render for ViewerApp {
    fn render(&mut self, window: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        let title = self
            .tabs
            .get(self.active)
            .map(|tab| format!("{} - gpui_md_viewer", tab.title))
            .unwrap_or_else(|| "gpui_md_viewer".to_string());
        window.set_window_title(&title);
        let theme = Theme::for_dark(self.dark);
        let mut root = div()
            .size_full()
            .flex()
            .flex_row()
            .bg(theme.bg)
            .text_color(theme.text);
        root = root.child(self.render_activity_bar(cx, theme));
        if self.sidebar_visible {
            root = root.child(self.render_sidebar(cx, theme));
        }
        let mut main = div()
            .flex()
            .flex_col()
            .flex_1()
            .min_w(px(0.))
            .h_full();
        main = main.child(self.render_top_bar(cx, theme));
        main = main.child(self.render_tab_bar(cx, theme));
        main = main.child(self.render_content(cx, theme));
        main = main.child(self.render_status_bar(theme));
        root.child(main)
    }
}

fn first_path_argument() -> Option<PathBuf> {
    std::env::args()
        .skip(1)
        .find(|arg| !arg.starts_with('-'))
        .map(PathBuf::from)
}

fn main() {
    // Required for GPUI native GPU rendering on Windows when WebView is not used?
    // No WebView here; keep default backend.
    let initial = first_path_argument();
    application()
        .with_assets(gpui_kit::assets::Assets)
        .run(move |cx| {
            gpui_kit::init(cx);
            let initial = initial.clone();
            gpui_kit::open_window(WindowOptions::default(), cx, move |_window, cx| {
                let initial = initial.clone();
                cx.new(|cx| ViewerApp::new(cx, initial))
            })
            .detach_and_log_err(cx);
        });
}
