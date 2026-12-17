//! Assemble qlitemd's HTML body, theme CSS and SVG assets into one page.

use base64::Engine as _;

use crate::mdhtml::RenderResult;

const LIGHT_CSS: &str = include_str!("../../../../resources/themes/light.css");
const DARK_CSS: &str = include_str!("../../../../resources/themes/dark.css");
const VIEWER_LIGHT_CSS: &str =
    include_str!("../../../qt_md_viewer/resources/themes/viewer-light.css");
const VIEWER_DARK_CSS: &str =
    include_str!("../../../qt_md_viewer/resources/themes/viewer-dark.css");

/// Assemble the document HTML. `prototype_style` selects the Qt viewer's
/// opt-in reading stylesheet instead of the library default.
pub fn assemble(result: &RenderResult, dark: bool, prototype_style: bool) -> String {
    let mut body = result.html.clone();
    for asset in &result.assets {
        let token = format!("qlitemd-asset:{}", asset.id);
        if !body.contains(&token) {
            continue;
        }
        let encoded = base64::engine::general_purpose::STANDARD.encode(asset.svg.as_bytes());
        let data_uri = format!("data:image/svg+xml;base64,{encoded}");
        body = body.replace(&token, &data_uri);
    }
    let css = match (dark, prototype_style) {
        (false, false) => LIGHT_CSS,
        (true, false) => DARK_CSS,
        (false, true) => VIEWER_LIGHT_CSS,
        (true, true) => VIEWER_DARK_CSS,
    };
    format!(
        "<!DOCTYPE html><html><head><meta charset=\"utf-8\">\
         <style>{css}</style></head><body><div class=\"md-page\">{body}</div></body></html>"
    )
}

/// Convert a local path into the base URL passed to litehtml for resolving
/// relative anchors/assets.
pub fn base_url_for(path: &std::path::Path) -> String {
    let mut url = String::from("file:///");
    let text = path.to_string_lossy().replace('\\', "/");
    url.push_str(text.trim_start_matches('/'));
    url
}
