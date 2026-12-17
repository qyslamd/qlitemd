//! litehtml layout bridge + GPUI canvas painting.

use std::cell::RefCell;
use std::collections::HashMap;
use std::ffi::{c_char, c_int, c_void, CStr, CString};
use std::path::PathBuf;
use std::rc::Rc;
use std::sync::{Arc, OnceLock};

use base64::Engine as _;
use gpui_kit::*;
use libloading::Library;

// ---------------------------------------------------------------------------
// C ABI matching native/bridge.h
// ---------------------------------------------------------------------------

#[repr(C)]
#[derive(Clone, Copy)]
struct LpFontDesc {
    family: *const c_char,
    size_px: c_int,
    weight: c_int,
    italic: c_int,
    decoration: c_int,
}

#[repr(C)]
#[derive(Default)]
struct LpFontMetrics {
    font_size: c_int,
    height: c_int,
    ascent: c_int,
    descent: c_int,
    x_height: c_int,
    sub_shift: c_int,
    super_shift: c_int,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct LpRect {
    pub x: c_int,
    pub y: c_int,
    pub width: c_int,
    pub height: c_int,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct LpCorners {
    top_left: c_int,
    top_right: c_int,
    bottom_right: c_int,
    bottom_left: c_int,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct LpBorderSide {
    width: c_int,
    rgba: u32,
    style: c_int,
}

type CreateFontFn =
    unsafe extern "C" fn(*mut c_void, *const LpFontDesc, *mut LpFontMetrics) -> usize;
type DeleteFontFn = unsafe extern "C" fn(*mut c_void, usize);
type TextWidthFn = unsafe extern "C" fn(*mut c_void, *const c_char, usize) -> c_int;
type DrawTextFn =
    unsafe extern "C" fn(*mut c_void, *const c_char, usize, u32, LpRect);
type DrawSolidFillFn = unsafe extern "C" fn(
    *mut c_void,
    LpRect,
    LpRect,
    u32,
    LpCorners,
);
type DrawBordersFn = unsafe extern "C" fn(
    *mut c_void,
    LpRect,
    *const LpBorderSide,
    LpCorners,
    c_int,
);
type DrawImageFn = unsafe extern "C" fn(
    *mut c_void,
    *const c_char,
    *const c_char,
    LpRect,
    LpRect,
    LpCorners,
);
type DrawListMarkerFn = unsafe extern "C" fn(
    *mut c_void,
    c_int,
    u32,
    LpRect,
    usize,
    c_int,
    *const c_char,
    *const c_char,
);
type PushClipFn = unsafe extern "C" fn(*mut c_void, LpRect, LpCorners);
type PopClipFn = unsafe extern "C" fn(*mut c_void);
type GetImageSizeFn = unsafe extern "C" fn(
    *mut c_void,
    *const c_char,
    *const c_char,
    *mut c_int,
    *mut c_int,
) -> c_int;
type LoadImageFn = unsafe extern "C" fn(*mut c_void, *const c_char, *const c_char, c_int);
type SetCursorFn = unsafe extern "C" fn(*mut c_void, *const c_char);
type AnchorClickFn = unsafe extern "C" fn(*mut c_void, *const c_char);
type LoadCssFn =
    unsafe extern "C" fn(*mut c_void, *const c_char, *const c_char) -> *const c_char;
type FreeCssFn = unsafe extern "C" fn(*mut c_void, *const c_char);

#[repr(C)]
struct LpCallbacks {
    user: *mut c_void,
    create_font: Option<CreateFontFn>,
    delete_font: Option<DeleteFontFn>,
    text_width: Option<TextWidthFn>,
    draw_text: Option<DrawTextFn>,
    draw_solid_fill: Option<DrawSolidFillFn>,
    draw_borders: Option<DrawBordersFn>,
    draw_image: Option<DrawImageFn>,
    draw_list_marker: Option<DrawListMarkerFn>,
    push_clip: Option<PushClipFn>,
    pop_clip: Option<PopClipFn>,
    get_image_size: Option<GetImageSizeFn>,
    load_image: Option<LoadImageFn>,
    set_cursor: Option<SetCursorFn>,
    anchor_click: Option<AnchorClickFn>,
    load_css: Option<LoadCssFn>,
    free_css: Option<FreeCssFn>,
}

#[repr(C)]
struct LpDocument {
    _private: [u8; 0],
}

type CreateDocFn = unsafe extern "C" fn(
    *const c_char,
    *const c_char,
    c_int,
    c_int,
    *const LpCallbacks,
) -> *mut LpDocument;
type DestroyDocFn = unsafe extern "C" fn(*mut LpDocument);
type LayoutDocFn = unsafe extern "C" fn(*mut LpDocument, c_int, c_int) -> c_int;
type DocMetricFn = unsafe extern "C" fn(*mut LpDocument) -> c_int;
type DrawDocFn = unsafe extern "C" fn(*mut LpDocument, c_int, c_int, LpRect);
type AnchorYFn = unsafe extern "C" fn(*mut LpDocument, *const c_char) -> c_int;
type LinkAtFn = unsafe extern "C" fn(
    *mut LpDocument,
    c_int,
    c_int,
    c_int,
    c_int,
    *mut c_char,
    c_int,
) -> c_int;
type MouseFn = unsafe extern "C" fn(*mut LpDocument, c_int, c_int, c_int, c_int);
type LeaveFn = unsafe extern "C" fn(*mut LpDocument);

struct Bridge {
    _lib: Library,
    create_doc: CreateDocFn,
    destroy_doc: DestroyDocFn,
    layout_doc: LayoutDocFn,
    doc_width: DocMetricFn,
    doc_height: DocMetricFn,
    draw_doc: DrawDocFn,
    anchor_y: AnchorYFn,
    link_at: LinkAtFn,
    mouse_down: MouseFn,
    mouse_move: MouseFn,
    mouse_up: MouseFn,
    mouse_leave: LeaveFn,
}

impl Bridge {
    fn load() -> Self {
        let mut candidates: Vec<PathBuf> = Vec::new();
        if let Ok(path) = std::env::var("LITEHTML_BRIDGE_DLL") {
            candidates.push(PathBuf::from(path));
        }
        let manifest = PathBuf::from(env!("CARGO_MANIFEST_DIR"));
        candidates.push(manifest.join("../build/qlitemd_litehtml_c.dll"));
        candidates.push(manifest.join("../build/Release/qlitemd_litehtml_c.dll"));
        candidates.push(PathBuf::from("build/qlitemd_litehtml_c.dll"));

        let path = candidates
            .iter()
            .find(|p| p.exists())
            .unwrap_or_else(|| {
                panic!(
                    "qlitemd_litehtml_c.dll not found; searched {:?}",
                    candidates
                )
            });
        unsafe {
            let lib = Library::new(path).unwrap_or_else(|e| {
                panic!("failed to load {:?}: {e}", path);
            });
            macro_rules! sym {
                ($name:literal, $ty:ty) => {{
                    let f: libloading::Symbol<$ty> = lib
                        .get(concat!($name, "\0").as_bytes())
                        .unwrap_or_else(|e| panic!("missing symbol {}: {e}", $name));
                    *f
                }};
            }
            Self {
                create_doc: sym!("lp_document_create", CreateDocFn),
                destroy_doc: sym!("lp_document_destroy", DestroyDocFn),
                layout_doc: sym!("lp_document_layout", LayoutDocFn),
                doc_width: sym!("lp_document_width", DocMetricFn),
                doc_height: sym!("lp_document_height", DocMetricFn),
                draw_doc: sym!("lp_document_draw", DrawDocFn),
                anchor_y: sym!("lp_document_anchor_y", AnchorYFn),
                link_at: sym!("lp_document_link_at", LinkAtFn),
                mouse_down: sym!("lp_document_mouse_down", MouseFn),
                mouse_move: sym!("lp_document_mouse_move", MouseFn),
                mouse_up: sym!("lp_document_mouse_up", MouseFn),
                mouse_leave: sym!("lp_document_mouse_leave", LeaveFn),
                _lib: lib,
            }
        }
    }
}

thread_local! {
    static BRIDGE: RefCell<Option<Bridge>> = const { RefCell::new(None) };
}

fn with_bridge<R>(f: impl FnOnce(&Bridge) -> R) -> R {
    BRIDGE.with(|cell| {
        let mut cell = cell.borrow_mut();
        if cell.is_none() {
            *cell = Some(Bridge::load());
        }
        f(cell.as_ref().unwrap())
    })
}

// ---------------------------------------------------------------------------
// Painting model recorded from litehtml draw callbacks
// ---------------------------------------------------------------------------

#[derive(Clone)]
pub struct FontSpec {
    font: Font,
    size: Pixels,
    decoration: c_int,
    height: Pixels,
    ascent: Pixels,
}

pub enum DrawCmd {
    Text {
        text: String,
        font: FontSpec,
        rgba: u32,
        rect: LpRect,
    },
    Fill {
        rect: LpRect,
        rgba: u32,
        radii: LpCorners,
    },
    Borders {
        rect: LpRect,
        sides: [LpBorderSide; 4],
        radii: LpCorners,
    },
    Image {
        src: String,
        base_url: String,
        rect: LpRect,
        radii: LpCorners,
    },
    ListMarker {
        marker_type: c_int,
        rgba: u32,
        rect: LpRect,
    },
    PushClip(LpRect),
    PopClip,
}

#[derive(Default)]
pub struct CallbackCtx {
    text_system: Option<Rc<WindowTextSystem>>,
    fonts: HashMap<usize, FontSpec>,
    next_font: usize,
    cmds: Vec<DrawCmd>,
    anchors: Vec<String>,
}

pub fn cstr(ptr: *const c_char) -> String {
    if ptr.is_null() {
        return String::new();
    }
    unsafe { CStr::from_ptr(ptr) }.to_string_lossy().into_owned()
}

pub fn family_list(css_family: &str) -> (String, Vec<String>) {
    let mut families: Vec<String> = css_family
        .split(',')
        .map(|part| part.trim().trim_matches('"').trim_matches('\'').to_string())
        .filter(|s| !s.is_empty())
        .collect();
    if families.is_empty() {
        families.push("Segoe UI".to_string());
    }
    let mapped = families
        .iter()
        .map(|name| match name.to_ascii_lowercase().as_str() {
            "serif" => "Times New Roman".to_string(),
            "sans-serif" | "system-ui" => "Segoe UI".to_string(),
            "monospace" => "Consolas".to_string(),
            "misans" => "Segoe UI".to_string(),
            _ => name.clone(),
        })
        .collect::<Vec<_>>();
    let first = mapped.first().cloned().unwrap_or_else(|| "Segoe UI".into());
    let rest = mapped.into_iter().skip(1).collect();
    (first, rest)
}

fn make_font(family: &str, weight: c_int, italic: bool) -> Font {
    let (first, rest) = family_list(family);
    let mut font = font(first);
    font.fallbacks = if rest.is_empty() {
        None
    } else {
        Some(FontFallbacks::from_fonts(rest))
    };
    font.weight = FontWeight(if weight > 0 { weight as f32 } else { 400.0 });
    font.style = if italic {
        FontStyle::Italic
    } else {
        FontStyle::Normal
    };
    font
}

unsafe extern "C" fn cb_create_font(
    user: *mut c_void,
    desc: *const LpFontDesc,
    metrics: *mut LpFontMetrics,
) -> usize {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    let desc = unsafe { &*desc };
    let family = cstr(desc.family);
    let size_px = desc.size_px.max(1);
    let font = make_font(&family, desc.weight, desc.italic != 0);
    let size = px(size_px as f32);

    let (ascent, descent, x_height, height) = if let Some(ts) = &ctx.text_system {
        let font_id = ts.resolve_font(&font);
        let ascent = ts.ascent(font_id, size);
        let descent = ts.descent(font_id, size);
        let x_height = ts.x_height(font_id, size);
        (ascent, descent, x_height, ascent + descent)
    } else {
        (
            px(size_px as f32 * 0.8),
            px(size_px as f32 * 0.2),
            px(size_px as f32 * 0.5),
            px(size_px as f32),
        )
    };

    if !metrics.is_null() {
        let m = unsafe { &mut *metrics };
        m.font_size = size_px;
        m.height = height.round().as_f32() as c_int;
        m.ascent = ascent.round().as_f32() as c_int;
        m.descent = descent.round().as_f32() as c_int;
        m.x_height = x_height.round().as_f32() as c_int;
        m.sub_shift = size_px / 5;
        m.super_shift = size_px / 3;
    }

    ctx.next_font += 1;
    let handle = ctx.next_font;
    ctx.fonts.insert(
        handle,
        FontSpec {
            font,
            size,
            decoration: desc.decoration,
            height,
            ascent,
        },
    );
    handle
}

unsafe extern "C" fn cb_delete_font(user: *mut c_void, font: usize) {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    ctx.fonts.remove(&font);
}

unsafe extern "C" fn cb_text_width(
    user: *mut c_void,
    text: *const c_char,
    font: usize,
) -> c_int {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    let Some(spec) = ctx.fonts.get(&font) else {
        return 0;
    };
    let Some(ts) = &ctx.text_system else {
        return 0;
    };
    let text = cstr(text);
    if text.is_empty() {
        return 0;
    }
    let text = text.replace(['\n', '\r'], "");
    let run = TextRun {
        len: text.len(),
        font: spec.font.clone(),
        color: rgba(0x000000ff).into(),
        ..Default::default()
    };
    let line = ts.shape_line(text.into(), spec.size, &[run], None);
    line.width().round().as_f32() as c_int
}

unsafe extern "C" fn cb_draw_text(
    user: *mut c_void,
    text: *const c_char,
    font: usize,
    rgba_color: u32,
    rect: LpRect,
) {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    let Some(spec) = ctx.fonts.get(&font).cloned() else {
        return;
    };
    let text = cstr(text).replace(['\n', '\r'], "");
    if text.trim().is_empty() {
        return;
    }
    ctx.cmds.push(DrawCmd::Text {
        text,
        font: spec,
        rgba: rgba_color,
        rect,
    });
}

unsafe extern "C" fn cb_draw_solid_fill(
    user: *mut c_void,
    rect: LpRect,
    clip: LpRect,
    rgba_color: u32,
    radii: LpCorners,
) {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    if rgba_color & 0xff == 0 {
        return;
    }
    let _ = clip;
    ctx.cmds.push(DrawCmd::Fill {
        rect,
        rgba: rgba_color,
        radii,
    });
}

unsafe extern "C" fn cb_draw_borders(
    user: *mut c_void,
    rect: LpRect,
    sides: *const LpBorderSide,
    radii: LpCorners,
    _root: c_int,
) {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    if sides.is_null() {
        return;
    }
    let sides = unsafe { std::ptr::read(sides as *const [LpBorderSide; 4]) };
    if sides.iter().all(|s| s.width <= 0) {
        return;
    }
    ctx.cmds.push(DrawCmd::Borders {
        rect,
        sides,
        radii,
    });
}

unsafe extern "C" fn cb_draw_image(
    user: *mut c_void,
    src: *const c_char,
    base_url: *const c_char,
    rect: LpRect,
    _clip: LpRect,
    radii: LpCorners,
) {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    ctx.cmds.push(DrawCmd::Image {
        src: cstr(src),
        base_url: cstr(base_url),
        rect,
        radii,
    });
}

unsafe extern "C" fn cb_draw_list_marker(
    user: *mut c_void,
    marker_type: c_int,
    rgba_color: u32,
    rect: LpRect,
    _font: usize,
    _index: c_int,
    _image: *const c_char,
    _image_base_url: *const c_char,
) {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    ctx.cmds.push(DrawCmd::ListMarker {
        marker_type,
        rgba: rgba_color,
        rect,
    });
}

unsafe extern "C" fn cb_push_clip(user: *mut c_void, rect: LpRect, _radii: LpCorners) {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    ctx.cmds.push(DrawCmd::PushClip(rect));
}

unsafe extern "C" fn cb_pop_clip(user: *mut c_void) {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    ctx.cmds.push(DrawCmd::PopClip);
}

pub fn svg_data_uri(src: &str) -> Option<Vec<u8>> {
    let encoded = src.strip_prefix("data:image/svg+xml;base64,")?;
    base64::engine::general_purpose::STANDARD
        .decode(encoded)
        .ok()
}

fn svg_options() -> resvg::usvg::Options<'static> {
    static FONTS: OnceLock<Arc<resvg::usvg::fontdb::Database>> = OnceLock::new();
    let db = FONTS.get_or_init(|| {
        let mut db = resvg::usvg::fontdb::Database::new();
        db.load_system_fonts();
        Arc::new(db)
    });
    let mut options = resvg::usvg::Options::default();
    options.fontdb = db.clone();
    options
}

pub fn svg_data_uri_size(src: &str) -> Option<(u32, u32)> {
    let data = svg_data_uri(src)?;
    let tree = resvg::usvg::Tree::from_data(&data, &svg_options()).ok()?;
    let size = tree.size();
    let w = size.width().ceil().max(1.0) as u32;
    let h = size.height().ceil().max(1.0) as u32;
    Some((w, h))
}

pub fn paint_svg_data_uri(src: &str, rect: LpRect, window: &mut Window) {
    paint_svg_image_at(src, rect, point(px(0.), px(0.)), window);
}

fn paint_svg_image_at(src: &str, rect: LpRect, origin: Point<Pixels>, window: &mut Window) {
    let Some(data) = svg_data_uri(src) else {
        return;
    };
    let Ok(tree) = resvg::usvg::Tree::from_data(&data, &svg_options()) else {
        return;
    };
    let size = tree.size();
    let w = size.width().ceil().max(1.0) as u32;
    let h = size.height().ceil().max(1.0) as u32;
    let Some(mut pixmap) = resvg::tiny_skia::Pixmap::new(w, h) else {
        return;
    };
    resvg::render(
        &tree,
        resvg::tiny_skia::Transform::default(),
        &mut pixmap.as_mut(),
    );
    let mut raw = pixmap.take();
    // GPUI RenderImage is premultiplied BGRA; resvg outputs premultiplied RGBA.
    for pixel in raw.chunks_exact_mut(4) {
        pixel.swap(0, 2);
    }
    let Some(image) = image::RgbaImage::from_raw(w, h, raw) else {
        return;
    };
    let render_image = RenderImage::new(vec![image::Frame::new(image)]);
    let bounds = rect_bounds_at(rect, origin);
    let _ = window.paint_image(
        bounds,
        bounds,
        Corners::default(),
        Arc::new(render_image),
        0,
        false,
    );
}

unsafe extern "C" fn cb_get_image_size(
    _user: *mut c_void,
    src: *const c_char,
    _base_url: *const c_char,
    width: *mut c_int,
    height: *mut c_int,
) -> c_int {
    let Some((w, h)) = svg_data_uri_size(&cstr(src)) else {
        return 0;
    };
    if !width.is_null() {
        unsafe { *width = w as c_int };
    }
    if !height.is_null() {
        unsafe { *height = h as c_int };
    }
    1
}

unsafe extern "C" fn cb_load_image(
    _user: *mut c_void,
    _src: *const c_char,
    _base_url: *const c_char,
    _redraw: c_int,
) {
}

unsafe extern "C" fn cb_set_cursor(_user: *mut c_void, _cursor: *const c_char) {}

unsafe extern "C" fn cb_anchor_click(user: *mut c_void, url: *const c_char) {
    let ctx = unsafe { &mut *(user as *mut CallbackCtx) };
    ctx.anchors.push(cstr(url));
}

unsafe extern "C" fn cb_load_css(
    _user: *mut c_void,
    _url: *const c_char,
    _base_url: *const c_char,
) -> *const c_char {
    std::ptr::null()
}

unsafe extern "C" fn cb_free_css(_user: *mut c_void, _css: *const c_char) {}

fn make_callbacks(user: *mut c_void) -> LpCallbacks {
    LpCallbacks {
        user,
        create_font: Some(cb_create_font),
        delete_font: Some(cb_delete_font),
        text_width: Some(cb_text_width),
        draw_text: Some(cb_draw_text),
        draw_solid_fill: Some(cb_draw_solid_fill),
        draw_borders: Some(cb_draw_borders),
        draw_image: Some(cb_draw_image),
        draw_list_marker: Some(cb_draw_list_marker),
        push_clip: Some(cb_push_clip),
        pop_clip: Some(cb_pop_clip),
        get_image_size: Some(cb_get_image_size),
        load_image: Some(cb_load_image),
        set_cursor: Some(cb_set_cursor),
        anchor_click: Some(cb_anchor_click),
        load_css: Some(cb_load_css),
        free_css: Some(cb_free_css),
    }
}

// ---------------------------------------------------------------------------
// Document + view
// ---------------------------------------------------------------------------

pub struct DocState {
    html: String,
    base_url: String,
    doc: *mut LpDocument,
    ctx: Box<CallbackCtx>,
    width: c_int,
    height: c_int,
}

impl DocState {
    pub fn new(html: String, base_url: String) -> Self {
        Self {
            html,
            base_url,
            doc: std::ptr::null_mut(),
            ctx: Box::new(CallbackCtx::default()),
            width: 0,
            height: 0,
        }
    }

    pub fn ensure(&mut self, width: c_int, height: c_int, window: &mut Window) {
        let width = width.max(64);
        let height = height.max(64);
        let ts = window.text_system().clone();
        self.ctx.text_system = Some(ts);
        if self.doc.is_null() {
            let html = CString::new(self.html.as_str()).unwrap_or_default();
            let base = CString::new(self.base_url.as_str()).unwrap_or_default();
            let user = (&mut *self.ctx) as *mut CallbackCtx as *mut c_void;
            let callbacks = make_callbacks(user);
            self.doc = with_bridge(|bridge| unsafe {
                (bridge.create_doc)(html.as_ptr(), base.as_ptr(), width, height, &callbacks)
            });
            self.width = width;
            self.height = with_bridge(|bridge| unsafe {
                if self.doc.is_null() {
                    0
                } else {
                    (bridge.doc_height)(self.doc)
                }
            });
        }
        if !self.doc.is_null() && self.width != width {
            let h = with_bridge(|bridge| unsafe {
                (bridge.layout_doc)(self.doc, width, height)
            });
            self.width = width;
            self.height = h;
        }
        self.ctx.text_system = None;
    }

    pub fn draw(&mut self, scroll: i32, viewport: LpRect) -> Vec<DrawCmd> {
        if self.doc.is_null() {
            return Vec::new();
        }
        self.ctx.cmds.clear();
        with_bridge(|bridge| unsafe {
            (bridge.draw_doc)(self.doc, 0, scroll, viewport);
        });
        std::mem::take(&mut self.ctx.cmds)
    }

    pub fn width(&self) -> c_int {
        self.width
    }

    pub fn height(&self) -> c_int {
        self.height
    }

    pub fn anchor_y(&self, name: &str) -> c_int {
        if self.doc.is_null() {
            return -1;
        }
        let name = CString::new(name).unwrap_or_default();
        with_bridge(|bridge| unsafe { (bridge.anchor_y)(self.doc, name.as_ptr()) })
    }

    pub fn take_anchor_click(&mut self) -> Option<String> {
        self.ctx.anchors.pop()
    }

    pub fn link_at(&self, doc_x: c_int, doc_y: c_int, client_x: c_int, client_y: c_int) -> Option<String> {
        if self.doc.is_null() {
            return None;
        }
        let mut buf = [0u8; 2048];
        let hit = with_bridge(|bridge| unsafe {
            (bridge.link_at)(
                self.doc,
                doc_x,
                doc_y,
                client_x,
                client_y,
                buf.as_mut_ptr() as *mut c_char,
                buf.len() as c_int,
            )
        });
        if hit == 0 {
            None
        } else {
            Some(cstr(buf.as_ptr() as *const c_char))
        }
    }

    pub fn mouse_down(&mut self, doc_x: c_int, doc_y: c_int, client_x: c_int, client_y: c_int) {
        if !self.doc.is_null() {
            with_bridge(|bridge| unsafe { (bridge.mouse_down)(self.doc, doc_x, doc_y, client_x, client_y) });
        }
    }

    pub fn mouse_move(&mut self, doc_x: c_int, doc_y: c_int, client_x: c_int, client_y: c_int) {
        if !self.doc.is_null() {
            with_bridge(|bridge| unsafe { (bridge.mouse_move)(self.doc, doc_x, doc_y, client_x, client_y) });
        }
    }

    pub fn mouse_up(&mut self, doc_x: c_int, doc_y: c_int, client_x: c_int, client_y: c_int) {
        if !self.doc.is_null() {
            with_bridge(|bridge| unsafe { (bridge.mouse_up)(self.doc, doc_x, doc_y, client_x, client_y) });
        }
    }

    pub fn mouse_leave(&mut self) {
        if !self.doc.is_null() {
            with_bridge(|bridge| unsafe { (bridge.mouse_leave)(self.doc) });
        }
    }
}

impl Drop for DocState {
    fn drop(&mut self) {
        if !self.doc.is_null() {
            with_bridge(|bridge| unsafe { (bridge.destroy_doc)(self.doc) });
        }
    }
}

pub fn rect_bounds(r: LpRect) -> Bounds<Pixels> {
    Bounds {
        origin: point(px(r.x as f32), px(r.y as f32)),
        size: size(px(r.width as f32), px(r.height as f32)),
    }
}

fn rect_bounds_at(r: LpRect, origin: Point<Pixels>) -> Bounds<Pixels> {
    Bounds {
        origin: point(origin.x + px(r.x as f32), origin.y + px(r.y as f32)),
        size: size(px(r.width as f32), px(r.height as f32)),
    }
}

pub fn corner_radii(r: LpCorners) -> Corners<Pixels> {
    Corners {
        top_left: px(r.top_left as f32),
        top_right: px(r.top_right as f32),
        bottom_right: px(r.bottom_right as f32),
        bottom_left: px(r.bottom_left as f32),
    }
}

pub fn paint_cmd(cmd: DrawCmd, origin: Point<Pixels>, window: &mut Window, cx: &mut App) {
    match cmd {
        DrawCmd::Text {
            text,
            font,
            rgba: color,
            rect,
        } => {
            if text.is_empty() || rect.width <= 0 || rect.height <= 0 {
                return;
            }
            let run = TextRun {
                len: text.len(),
                font: font.font.clone(),
                color: rgba(color).into(),
                ..Default::default()
            };
            let line = window
                .text_system()
                .shape_line(text.into(), font.size, &[run], None);
            let text_origin =
                point(origin.x + px(rect.x as f32), origin.y + px(rect.y as f32));
            let line_height = px(rect.height.max(1) as f32);
            if let Err(err) =
                line.paint(text_origin, line_height, TextAlign::Left, None, window, cx)
            {
                eprintln!("paint text failed: {err:?}");
            }
        }
        DrawCmd::Fill { rect, rgba: color, radii } => {
            if rect.width <= 0 || rect.height <= 0 {
                return;
            }
            let mut quad = fill(rect_bounds_at(rect, origin), rgba(color));
            quad.corner_radii = corner_radii(radii);
            window.paint_quad(quad);
        }
        DrawCmd::Borders { rect, sides, radii } => {
            if rect.width <= 0 || rect.height <= 0 {
                return;
            }
            let mut quad = fill(rect_bounds_at(rect, origin), rgba(0x00000000));
            quad.corner_radii = corner_radii(radii);
            quad.border_widths = Edges {
                left: px(sides[0].width.max(0) as f32),
                top: px(sides[1].width.max(0) as f32),
                right: px(sides[2].width.max(0) as f32),
                bottom: px(sides[3].width.max(0) as f32),
            };
            quad.border_color = rgba(sides[1].rgba).into();
            window.paint_quad(quad);
        }
        DrawCmd::ListMarker {
            marker_type,
            rgba: color,
            rect,
        } => {
            // 2 = disc, 3 = square (litehtml::list_style_type)
            if marker_type == 2 || marker_type == 3 {
                let mut quad = fill(rect_bounds_at(rect, origin), rgba(color));
                quad.corner_radii = if marker_type == 2 {
                    Corners {
                        top_left: px(rect.width as f32 / 2.0),
                        top_right: px(rect.width as f32 / 2.0),
                        bottom_right: px(rect.width as f32 / 2.0),
                        bottom_left: px(rect.width as f32 / 2.0),
                    }
                } else {
                    Corners::default()
                };
                window.paint_quad(quad);
            }
        }
        DrawCmd::Image { src, rect, .. } => {
            paint_svg_image_at(&src, rect, origin, window);
        }
        DrawCmd::PushClip(_) | DrawCmd::PopClip => {}
    }
}

pub fn paint_commands(
    cmds: Vec<DrawCmd>,
    canvas_bounds: Bounds<Pixels>,
    window: &mut Window,
    cx: &mut App,
) {
    let origin = canvas_bounds.origin;
    let mut clips: Vec<Bounds<Pixels>> = vec![canvas_bounds];
    for cmd in cmds {
        match cmd {
            DrawCmd::PushClip(rect) => {
                let current = *clips.last().unwrap_or(&canvas_bounds);
                let next = current.intersect(&rect_bounds_at(rect, origin));
                clips.push(next);
            }
            DrawCmd::PopClip => {
                if clips.len() > 1 {
                    clips.pop();
                }
            }
            other => {
                let clip = *clips.last().unwrap_or(&canvas_bounds);
                window.with_content_mask(Some(ContentMask { bounds: clip }), |window| {
                    paint_cmd(other, origin, window, cx);
                });
            }
        }
    }
}

