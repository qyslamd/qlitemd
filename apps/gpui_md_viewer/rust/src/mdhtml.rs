//! Safe-ish FFI wrapper around qlitemd_mdhtml_c (C ABI v5).

use std::ffi::{c_char, c_int, c_void, CStr, CString};
use std::path::PathBuf;

use libloading::Library;

const ABI_VERSION: u32 = 5;

#[repr(C)]
struct MdhtmlPipeline {
    _private: [u8; 0],
}

#[repr(C)]
struct MdhtmlResult {
    _private: [u8; 0],
}

#[repr(C)]
struct MdhtmlJob {
    _private: [u8; 0],
}

#[repr(C)]
struct MdhtmlFontMetrics {
    struct_size: u32,
    user_data: *mut c_void,
    resolve_family: *mut c_void,
    measure_text: *mut c_void,
    fingerprint: *mut c_void,
}

#[repr(C)]
struct MdhtmlRenderOptions {
    struct_size: u32,
    theme: c_int,
    formula_color_rgba: u32,
    formula_enabled: c_int,
    mermaid_enabled: c_int,
    code_line_numbers: c_int,
    admonition_mode: c_int,
    mermaid_backend: c_int,
    formula_backend: c_int,
}

#[repr(C)]
struct MdhtmlStats {
    struct_size: u32,
    source_chars: c_int,
    html_chars: c_int,
    headings: c_int,
    code_blocks: c_int,
    formulas: c_int,
    mermaid_blocks: c_int,
    asset_count: c_int,
    worker_tasks: c_int,
    worker_failures: c_int,
    parse_ms: i64,
    collect_ms: i64,
    worker_ms: i64,
    assemble_ms: i64,
    blocks: c_int,
}

type AbiVersionFn = unsafe extern "C" fn() -> u32;
type VersionStringFn = unsafe extern "C" fn() -> *const c_char;
type OptionsInitFn = unsafe extern "C" fn(*mut MdhtmlRenderOptions);
type PipelineCreateFn = unsafe extern "C" fn() -> *mut MdhtmlPipeline;
type PipelineDestroyFn = unsafe extern "C" fn(*mut MdhtmlPipeline);
type RenderFn = unsafe extern "C" fn(
    *mut MdhtmlPipeline,
    *const c_char,
    *const MdhtmlRenderOptions,
) -> *mut MdhtmlResult;
type RenderAsyncFn = unsafe extern "C" fn(
    *mut MdhtmlPipeline,
    *const c_char,
    *const MdhtmlRenderOptions,
    *const c_void,
    *mut c_void,
) -> *mut MdhtmlJob;
type JobWaitFn = unsafe extern "C" fn(*mut MdhtmlJob) -> *mut MdhtmlResult;
type JobDestroyFn = unsafe extern "C" fn(*mut MdhtmlJob);
type ResultDestroyFn = unsafe extern "C" fn(*mut MdhtmlResult);
type ResultOkFn = unsafe extern "C" fn(*const MdhtmlResult) -> c_int;
type ResultErrorFn = unsafe extern "C" fn(*const MdhtmlResult) -> *const c_char;
type ResultHtmlFn = unsafe extern "C" fn(*const MdhtmlResult) -> *const c_char;
type AssetCountFn = unsafe extern "C" fn(*const MdhtmlResult) -> usize;
type AssetIdFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> *const c_char;
type AssetKindFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> c_int;
type AssetSvgFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> *const c_char;
type AssetIntFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> c_int;
type OutlineCountFn = unsafe extern "C" fn(*const MdhtmlResult) -> usize;
type OutlineLevelFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> c_int;
type OutlineTextFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> *const c_char;
type OutlineAnchorFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> *const c_char;
type OutlineIdFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> *const c_char;
type CodeCountFn = unsafe extern "C" fn(*const MdhtmlResult) -> usize;
type CodeIdFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> *const c_char;
type CodeLangFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> *const c_char;
type CodeCodeFn = unsafe extern "C" fn(*const MdhtmlResult, usize) -> *const c_char;
type StatsFn = unsafe extern "C" fn(*const MdhtmlResult, *mut MdhtmlStats) -> c_int;

struct CoreLib {
    _lib: Library,
    version: String,
    render: RenderFn,
    render_async: RenderAsyncFn,
    job_wait: JobWaitFn,
    job_destroy: JobDestroyFn,
    result_destroy: ResultDestroyFn,
    result_ok: ResultOkFn,
    result_error: ResultErrorFn,
    result_html: ResultHtmlFn,
    asset_count: AssetCountFn,
    asset_id: AssetIdFn,
    asset_kind: AssetKindFn,
    asset_svg: AssetSvgFn,
    asset_width: AssetIntFn,
    asset_height: AssetIntFn,
    asset_display: AssetIntFn,
    outline_count: OutlineCountFn,
    outline_level: OutlineLevelFn,
    outline_text: OutlineTextFn,
    outline_anchor: OutlineAnchorFn,
    outline_id: OutlineIdFn,
    code_count: CodeCountFn,
    code_id: CodeIdFn,
    code_lang: CodeLangFn,
    code_code: CodeCodeFn,
    stats: StatsFn,
}

#[derive(Clone, Debug)]
pub struct MdAsset {
    pub id: String,
    pub svg: String,
    pub width: i32,
    pub height: i32,
    pub display: bool,
    pub kind: i32,
}

#[derive(Clone, Debug)]
pub struct OutlineItem {
    pub level: i32,
    pub text: String,
    pub anchor: String,
    pub id: String,
}

#[derive(Clone, Debug)]
pub struct CodeBlock {
    pub id: String,
    pub language: String,
    pub code: String,
}

#[derive(Clone, Debug, Default)]
pub struct RenderStats {
    pub source_chars: i32,
    pub headings: i32,
    pub code_blocks: i32,
    pub formulas: i32,
    pub mermaid_blocks: i32,
    pub blocks: i32,
    pub total_ms: i64,
}

#[derive(Clone, Debug)]
pub struct RenderResult {
    pub html: String,
    pub assets: Vec<MdAsset>,
    pub outline: Vec<OutlineItem>,
    pub code_blocks: Vec<CodeBlock>,
    pub stats: RenderStats,
}

pub struct MdHtml {
    _lib: CoreLib,
    pipeline: *mut MdhtmlPipeline,
    version: String,
}

fn cstr_or_empty(ptr: *const c_char) -> String {
    if ptr.is_null() {
        return String::new();
    }
    unsafe { CStr::from_ptr(ptr) }
        .to_string_lossy()
        .into_owned()
}

fn core_candidates() -> Vec<PathBuf> {
    let mut candidates = Vec::new();
    if let Ok(path) = std::env::var("QLITEMD_MDHTML_DLL") {
        candidates.push(PathBuf::from(path));
    }
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            candidates.push(dir.join("qlitemd_mdhtml_c.dll"));
            candidates.push(dir.join("bin/qlitemd_mdhtml_c.dll"));
        }
    }
    let manifest = PathBuf::from(env!("CARGO_MANIFEST_DIR"));
    candidates.push(manifest.join("../../../build_core_x64/bin/qlitemd_mdhtml_c.dll"));
    candidates.push(manifest.join("../../../examples/avalonia_mdhtml/bin/x64/Release/net10.0/qlitemd_mdhtml_c.dll"));
    candidates.push(manifest.join("../bin/qlitemd_mdhtml_c.dll"));
    candidates
}

fn load_core_lib() -> Result<CoreLib, String> {
    let path = core_candidates()
        .into_iter()
        .find(|p| p.exists())
        .ok_or_else(|| "qlitemd_mdhtml_c.dll not found (set QLITEMD_MDHTML_DLL)".to_string())?;
    // Native formula/mermaid backends sit next to the core DLL and are loaded
    // by the Windows loader; make sure that directory is searchable.
    if let Some(dir) = path.parent() {
        #[cfg(target_os = "windows")]
        {
            let dir_str = dir.to_string_lossy().into_owned();
            let mut search = std::env::var("PATH").unwrap_or_default();
            if !search.to_lowercase().contains(&dir_str.to_lowercase()) {
                search = format!("{dir_str};{search}");
                std::env::set_var("PATH", search);
            }
        }
        #[cfg(not(target_os = "windows"))]
        let _ = dir;
    }
    unsafe {
        let lib = Library::new(&path).map_err(|e| format!("load {:?}: {e}", path))?;
        macro_rules! sym {
            ($name:literal, $ty:ty) => {{
                let f: libloading::Symbol<$ty> = lib
                    .get(concat!($name, "\0").as_bytes())
                    .map_err(|e| format!("missing {}: {e}", $name))?;
                *f
            }};
        }
        let abi_check: AbiVersionFn = sym!("mdhtml_abi_version", AbiVersionFn);
        let abi = abi_check();
        if abi != ABI_VERSION {
            return Err(format!(
                "qlitemd_mdhtml_c ABI {abi} does not match binding {ABI_VERSION}"
            ));
        }
        let version_string: VersionStringFn = sym!("mdhtml_version_string", VersionStringFn);
        let version = cstr_or_empty(version_string());
        Ok(CoreLib {
            version,
            render: sym!("mdhtml_render", RenderFn),
            render_async: sym!("mdhtml_render_async", RenderAsyncFn),
            job_wait: sym!("mdhtml_job_wait", JobWaitFn),
            job_destroy: sym!("mdhtml_job_destroy", JobDestroyFn),
            result_destroy: sym!("mdhtml_result_destroy", ResultDestroyFn),
            result_ok: sym!("mdhtml_result_ok", ResultOkFn),
            result_error: sym!("mdhtml_result_error", ResultErrorFn),
            result_html: sym!("mdhtml_result_html", ResultHtmlFn),
            asset_count: sym!("mdhtml_result_asset_count", AssetCountFn),
            asset_id: sym!("mdhtml_result_asset_id", AssetIdFn),
            asset_kind: sym!("mdhtml_result_asset_kind", AssetKindFn),
            asset_svg: sym!("mdhtml_result_asset_svg", AssetSvgFn),
            asset_width: sym!("mdhtml_result_asset_width", AssetIntFn),
            asset_height: sym!("mdhtml_result_asset_height", AssetIntFn),
            asset_display: sym!("mdhtml_result_asset_display", AssetIntFn),
            outline_count: sym!("mdhtml_result_outline_count", OutlineCountFn),
            outline_level: sym!("mdhtml_result_outline_level", OutlineLevelFn),
            outline_text: sym!("mdhtml_result_outline_text", OutlineTextFn),
            outline_anchor: sym!("mdhtml_result_outline_anchor", OutlineAnchorFn),
            outline_id: sym!("mdhtml_result_outline_id", OutlineIdFn),
            code_count: sym!("mdhtml_result_code_block_count", CodeCountFn),
            code_id: sym!("mdhtml_result_code_block_id", CodeIdFn),
            code_lang: sym!("mdhtml_result_code_block_language", CodeLangFn),
            code_code: sym!("mdhtml_result_code_block_code", CodeCodeFn),
            stats: sym!("mdhtml_result_stats", StatsFn),
            _lib: lib,
            // Keep the unused-symbol warnings quiet if the ABI grows later.
        })
    }
}

impl MdHtml {
    pub fn new() -> Result<Self, String> {
        let lib = load_core_lib()?;
        unsafe {
            let options_init: OptionsInitFn =
                *lib._lib
                    .get(b"mdhtml_render_options_init\0")
                    .map_err(|e| format!("missing mdhtml_render_options_init: {e}"))?;
            let opts = make_options(&options_init, false);
            let _ = opts;
            let pipeline_create: PipelineCreateFn =
                *lib._lib
                    .get(b"mdhtml_pipeline_create\0")
                    .map_err(|e| format!("missing mdhtml_pipeline_create: {e}"))?;
            let pipeline = pipeline_create();
            if pipeline.is_null() {
                return Err("mdhtml_pipeline_create returned NULL".to_string());
            }
            let version = lib.version.clone();
            Ok(Self {
                pipeline,
                _lib: lib,
                version,
            })
        }
    }

    pub fn version(&self) -> &str {
        &self.version
    }

    pub fn render(&self, markdown: &str, dark: bool) -> Result<RenderResult, String> {
        let md = CString::new(markdown).map_err(|_| "markdown contains NUL".to_string())?;
        unsafe {
            let options_init: OptionsInitFn =
                *self
                    ._lib
                    ._lib
                    .get(b"mdhtml_render_options_init\0")
                    .map_err(|e| format!("missing mdhtml_render_options_init: {e}"))?;
            let options = make_options(&options_init, dark);
            let raw = (self._lib.render)(self.pipeline, md.as_ptr(), &options);
            if raw.is_null() {
                return Err("mdhtml_render returned NULL".to_string());
            }
            let result = self.read_result(raw);
            (self._lib.result_destroy)(raw);
            result
        }
    }

    unsafe fn read_result(&self, raw: *mut MdhtmlResult) -> Result<RenderResult, String> {
        if (self._lib.result_ok)(raw) == 0 {
            let error = cstr_or_empty((self._lib.result_error)(raw));
            return Err(if error.is_empty() {
                "render failed".to_string()
            } else {
                error
            });
        }
        let html = cstr_or_empty((self._lib.result_html)(raw));
        let mut assets = Vec::new();
        let asset_count = (self._lib.asset_count)(raw);
        for i in 0..asset_count {
            let id = cstr_or_empty((self._lib.asset_id)(raw, i));
            let svg = cstr_or_empty((self._lib.asset_svg)(raw, i));
            if id.is_empty() || svg.is_empty() {
                continue;
            }
            assets.push(MdAsset {
                id,
                svg,
                width: (self._lib.asset_width)(raw, i),
                height: (self._lib.asset_height)(raw, i),
                display: (self._lib.asset_display)(raw, i) != 0,
                kind: (self._lib.asset_kind)(raw, i),
            });
        }
        let mut outline = Vec::new();
        let outline_count = (self._lib.outline_count)(raw);
        for i in 0..outline_count {
            outline.push(OutlineItem {
                level: (self._lib.outline_level)(raw, i),
                text: cstr_or_empty((self._lib.outline_text)(raw, i)),
                anchor: cstr_or_empty((self._lib.outline_anchor)(raw, i)),
                id: cstr_or_empty((self._lib.outline_id)(raw, i)),
            });
        }
        let mut code_blocks = Vec::new();
        let code_count = (self._lib.code_count)(raw);
        for i in 0..code_count {
            code_blocks.push(CodeBlock {
                id: cstr_or_empty((self._lib.code_id)(raw, i)),
                language: cstr_or_empty((self._lib.code_lang)(raw, i)),
                code: cstr_or_empty((self._lib.code_code)(raw, i)),
            });
        }
        let mut stats = MdhtmlStats {
            struct_size: std::mem::size_of::<MdhtmlStats>() as u32,
            source_chars: 0,
            html_chars: 0,
            headings: 0,
            code_blocks: 0,
            formulas: 0,
            mermaid_blocks: 0,
            asset_count: 0,
            worker_tasks: 0,
            worker_failures: 0,
            parse_ms: 0,
            collect_ms: 0,
            worker_ms: 0,
            assemble_ms: 0,
            blocks: 0,
        };
        let _ = (self._lib.stats)(raw, &mut stats);
        Ok(RenderResult {
            html,
            assets,
            outline,
            code_blocks,
            stats: RenderStats {
                source_chars: stats.source_chars,
                headings: stats.headings,
                code_blocks: stats.code_blocks,
                formulas: stats.formulas,
                mermaid_blocks: stats.mermaid_blocks,
                blocks: stats.blocks,
                total_ms: stats.parse_ms
                    + stats.collect_ms
                    + stats.worker_ms
                    + stats.assemble_ms,
            },
        })
    }

    pub fn _render_async_hint(&self) {
        let _ = (self._lib.render_async, self._lib.job_wait, self._lib.job_destroy);
    }
}

impl Drop for MdHtml {
    fn drop(&mut self) {
        if !self.pipeline.is_null() {
            unsafe {
                let destroy: PipelineDestroyFn =
                    *self
                        ._lib
                        ._lib
                        .get(b"mdhtml_pipeline_destroy\0")
                        .expect("pipeline destroy symbol");
                destroy(self.pipeline);
            }
        }
    }
}

unsafe fn make_options(
    init: &OptionsInitFn,
    dark: bool,
) -> MdhtmlRenderOptions {
    let mut options = std::mem::MaybeUninit::<MdhtmlRenderOptions>::zeroed();
    init(options.as_mut_ptr());
    let mut options = options.assume_init();
    options.theme = if dark { 1 } else { 0 };
    options.formula_color_rgba = if dark { 0xE6EDF3FF } else { 0x24292EFF };
    options.formula_enabled = 1;
    options.mermaid_enabled = 1;
    options.code_line_numbers = 1;
    options
}
