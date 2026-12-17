#include "bridge.h"

#include <litehtml.h>
#include <litehtml/master_css.h>

#include <algorithm>
#include <cctype>
#include <functional>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

uint32_t Rgba(const litehtml::web_color& color) {
  return (static_cast<uint32_t>(color.red) << 24) |
         (static_cast<uint32_t>(color.green) << 16) |
         (static_cast<uint32_t>(color.blue) << 8) |
         static_cast<uint32_t>(color.alpha);
}

lp_rect ToRect(const litehtml::position& pos) {
  return lp_rect{static_cast<int>(pos.x), static_cast<int>(pos.y),
                 static_cast<int>(pos.width), static_cast<int>(pos.height)};
}

lp_corners ToCorners(const litehtml::border_radiuses& r) {
  return lp_corners{static_cast<int>(r.top_left_x),
                    static_cast<int>(r.top_right_x),
                    static_cast<int>(r.bottom_right_x),
                    static_cast<int>(r.bottom_left_x)};
}

// Mirrors container_qpainter's resolveUrl without QUrl: enough for
// relative paths, fragments and absolute URLs used by the spike.
std::string ResolveUrl(const std::string& url, const std::string& base) {
  if (url.empty()) {
    return url;
  }
  if (url[0] == '#' || url.rfind("copy:", 0) == 0 ||
      url.rfind("qlitemd-", 0) == 0) {
    return url;
  }
  const std::size_t scheme = url.find("://");
  if (scheme != std::string::npos) {
    return url;
  }
  if (base.empty()) {
    return url;
  }
  std::string page_base = base;
  const std::size_t hash = page_base.find('#');
  if (hash != std::string::npos) {
    page_base.erase(hash);
  }
  if (!url.empty() && url[0] == '/') {
    const std::size_t scheme_pos = page_base.find("://");
    std::size_t slash = std::string::npos;
    if (scheme_pos != std::string::npos) {
      slash = page_base.find('/', scheme_pos + 3);
    } else {
      slash = page_base.find('/');
    }
    if (slash != std::string::npos) {
      page_base.erase(slash);
    }
    return page_base + url;
  }
  while (!page_base.empty() && page_base.back() != '/') {
    page_base.pop_back();
  }
  return page_base + url;
}

class BridgeContainer final : public litehtml::document_container {
 public:
  explicit BridgeContainer(const lp_callbacks& callbacks)
      : callbacks_(callbacks) {}

  litehtml::uint_ptr create_font(const litehtml::font_description& descr,
                                 const litehtml::document* doc,
                                 litehtml::font_metrics* fm) override {
    (void)doc;
    lp_font_metrics metrics{};
    lp_font_desc desc{};
    desc.family = descr.family.c_str();
    desc.size_px = static_cast<int>(descr.size);
    desc.weight = descr.weight;
    desc.italic = descr.style == litehtml::font_style_italic ? 1 : 0;
    desc.decoration = descr.decoration_line;
    const uintptr_t font = callbacks_.create_font
                               ? callbacks_.create_font(callbacks_.user, &desc,
                                                        &metrics)
                               : 0;
    if (fm != nullptr) {
      fm->font_size = metrics.font_size > 0 ? metrics.font_size : desc.size_px;
      fm->height = metrics.height > 0 ? metrics.height : desc.size_px;
      fm->ascent = metrics.ascent > 0 ? metrics.ascent : desc.size_px * 3 / 4;
      fm->descent = metrics.descent > 0 ? metrics.descent : desc.size_px / 4;
      fm->x_height =
          metrics.x_height > 0 ? metrics.x_height : desc.size_px / 2;
      fm->draw_spaces = true;
      fm->sub_shift =
          metrics.sub_shift > 0 ? metrics.sub_shift : desc.size_px / 5;
      fm->super_shift =
          metrics.super_shift > 0 ? metrics.super_shift : desc.size_px / 3;
    }
    return font;
  }

  void delete_font(litehtml::uint_ptr hFont) override {
    if (callbacks_.delete_font) {
      callbacks_.delete_font(callbacks_.user, hFont);
    }
  }

  litehtml::pixel_t text_width(const char* text,
                               litehtml::uint_ptr hFont) override {
    if (!callbacks_.text_width) {
      return 0;
    }
    return callbacks_.text_width(callbacks_.user, text, hFont);
  }

  void draw_text(litehtml::uint_ptr hdc, const char* text,
                 litehtml::uint_ptr hFont, litehtml::web_color color,
                 const litehtml::position& pos) override {
    (void)hdc;
    if (callbacks_.draw_text) {
      callbacks_.draw_text(callbacks_.user, text, hFont, Rgba(color),
                           ToRect(pos));
    }
  }

  litehtml::pixel_t pt_to_px(float pt) const override {
    return static_cast<litehtml::pixel_t>(pt * 11.0f / 12.0f + 0.5f);
  }

  litehtml::pixel_t get_default_font_size() const override { return 16; }

  const char* get_default_font_name() const override { return "Segoe UI"; }

  void draw_list_marker(litehtml::uint_ptr hdc,
                        const litehtml::list_marker& marker) override {
    (void)hdc;
    if (!callbacks_.draw_list_marker) {
      return;
    }
    callbacks_.draw_list_marker(
        callbacks_.user, static_cast<int>(marker.marker_type),
        Rgba(marker.color), ToRect(marker.pos), marker.font, marker.index,
        marker.image.c_str(), marker.baseurl != nullptr ? marker.baseurl : "");
  }

  void load_image(const char* src, const char* baseurl,
                  bool redraw_on_ready) override {
    if (callbacks_.load_image) {
      callbacks_.load_image(callbacks_.user, src,
                            baseurl != nullptr ? baseurl : "",
                            redraw_on_ready ? 1 : 0);
    }
  }

  void get_image_size(const char* src, const char* baseurl,
                      litehtml::size& sz) override {
    sz.width = 0;
    sz.height = 0;
    if (!callbacks_.get_image_size) {
      return;
    }
    int width = 0;
    int height = 0;
    if (callbacks_.get_image_size(callbacks_.user, src,
                                  baseurl != nullptr ? baseurl : "", &width,
                                  &height)) {
      sz.width = width;
      sz.height = height;
    }
  }

  void draw_image(litehtml::uint_ptr hdc,
                  const litehtml::background_layer& layer,
                  const std::string& url,
                  const std::string& base_url) override {
    (void)hdc;
    if (layer.is_root || !callbacks_.draw_image) {
      return;
    }
    callbacks_.draw_image(callbacks_.user, url.c_str(), base_url.c_str(),
                          ToRect(layer.origin_box), ToRect(layer.clip_box),
                          ToCorners(layer.border_radius));
  }

  void draw_solid_fill(litehtml::uint_ptr hdc,
                       const litehtml::background_layer& layer,
                       const litehtml::web_color& color) override {
    (void)hdc;
    if (layer.is_root || !callbacks_.draw_solid_fill) {
      return;
    }
    callbacks_.draw_solid_fill(callbacks_.user, ToRect(layer.border_box),
                               ToRect(layer.clip_box), Rgba(color),
                               ToCorners(layer.border_radius));
  }

  void draw_linear_gradient(
      litehtml::uint_ptr hdc, const litehtml::background_layer& layer,
      const litehtml::background_layer::linear_gradient& gradient) override {
    (void)hdc;
    (void)layer;
    (void)gradient;
  }

  void draw_radial_gradient(
      litehtml::uint_ptr hdc, const litehtml::background_layer& layer,
      const litehtml::background_layer::radial_gradient& gradient) override {
    (void)hdc;
    (void)layer;
    (void)gradient;
  }

  void draw_conic_gradient(
      litehtml::uint_ptr hdc, const litehtml::background_layer& layer,
      const litehtml::background_layer::conic_gradient& gradient) override {
    (void)hdc;
    (void)layer;
    (void)gradient;
  }

  void draw_borders(litehtml::uint_ptr hdc, const litehtml::borders& borders,
                    const litehtml::position& draw_pos,
                    bool root) override {
    (void)hdc;
    if (!callbacks_.draw_borders) {
      return;
    }
    lp_border_side sides[4];
    auto fill = [](lp_border_side& out, const litehtml::border& border) {
      out.width = static_cast<int>(border.width);
      out.rgba = Rgba(border.color);
      out.style = static_cast<int>(border.style);
    };
    fill(sides[0], borders.left);
    fill(sides[1], borders.top);
    fill(sides[2], borders.right);
    fill(sides[3], borders.bottom);
    callbacks_.draw_borders(callbacks_.user, ToRect(draw_pos), sides,
                            ToCorners(borders.radius), root ? 1 : 0);
  }

  void set_caption(const char* caption) override {
    if (caption != nullptr) {
      caption_ = caption;
    }
  }

  void set_base_url(const char* base_url) override {
    if (base_url != nullptr) {
      base_url_ = base_url;
    }
  }

  void link(const std::shared_ptr<litehtml::document>& doc,
            const litehtml::element::ptr& el) override {
    (void)doc;
    (void)el;
  }

  void on_anchor_click(const char* url,
                       const litehtml::element::ptr& el) override {
    (void)el;
    if (callbacks_.anchor_click) {
      const std::string resolved = ResolveUrl(url, base_url_);
      callbacks_.anchor_click(callbacks_.user, resolved.c_str());
    }
  }

  void on_mouse_event(const litehtml::element::ptr& el,
                      litehtml::mouse_event event) override {
    (void)el;
    (void)event;
  }

  void set_cursor(const char* cursor) override {
    if (callbacks_.set_cursor) {
      callbacks_.set_cursor(callbacks_.user, cursor != nullptr ? cursor : "");
    }
  }

  void transform_text(litehtml::string& text,
                      litehtml::text_transform tt) override {
    if (tt == litehtml::text_transform_capitalize ||
        tt == litehtml::text_transform_uppercase) {
      std::transform(text.begin(), text.end(), text.begin(),
                     [](unsigned char c) {
                       return static_cast<char>(toupper(c));
                     });
    } else if (tt == litehtml::text_transform_lowercase) {
      std::transform(text.begin(), text.end(), text.begin(),
                     [](unsigned char c) {
                       return static_cast<char>(tolower(c));
                     });
    }
  }

  void import_css(litehtml::string& text, const litehtml::string& url,
                  litehtml::string& baseurl) override {
    if (!callbacks_.load_css) {
      return;
    }
    const std::string resolved = ResolveUrl(url, baseurl);
    const char* css = callbacks_.load_css(callbacks_.user, resolved.c_str(),
                                          baseurl.c_str());
    if (css != nullptr) {
      text = css;
      callbacks_.free_css(callbacks_.user, css);
    }
    const std::size_t slash = resolved.find_last_of('/');
    baseurl = slash == std::string::npos ? std::string() : resolved.substr(0, slash);
  }

  void set_clip(const litehtml::position& pos,
                const litehtml::border_radiuses& bdr_radius) override {
    if (callbacks_.push_clip) {
      callbacks_.push_clip(callbacks_.user, ToRect(pos), ToCorners(bdr_radius));
    }
  }

  void del_clip() override {
    if (callbacks_.pop_clip) {
      callbacks_.pop_clip(callbacks_.user);
    }
  }

  void get_viewport(litehtml::position& viewport) const override {
    viewport = litehtml::position(0, 0, viewport_width_, viewport_height_);
  }

  std::shared_ptr<litehtml::element> create_element(
      const char* tag_name, const litehtml::string_map& attributes,
      const std::shared_ptr<litehtml::document>& doc) override {
    (void)tag_name;
    (void)attributes;
    (void)doc;
    return {};
  }

  void get_media_features(litehtml::media_features& media) const override {
    media.type = litehtml::media_type_screen;
    media.width = viewport_width_;
    media.height = viewport_height_;
    media.device_width = viewport_width_;
    media.device_height = viewport_height_;
    media.color = 24;
    media.resolution = 96;
  }

  void get_language(litehtml::string& language,
                    litehtml::string& culture) const override {
    language = "en";
    culture = "US";
  }

  void set_viewport(int width, int height) {
    viewport_width_ = width;
    viewport_height_ = height;
  }

  const std::string& base_url() const { return base_url_; }
  const std::string& caption() const { return caption_; }

 private:
  lp_callbacks callbacks_;
  int viewport_width_ = 0;
  int viewport_height_ = 0;
  std::string base_url_;
  std::string caption_;
};

bool DeepestChildAtPoint(const litehtml::element::ptr& element,
                         litehtml::pixel_t x, litehtml::pixel_t y,
                         const std::function<bool(const litehtml::element::ptr&)>& action) {
  if (!element) {
    return false;
  }
  const litehtml::position& placement = element->get_placement();
  const bool empty = placement.width == 0 && placement.height == 0;
  const bool root_like = element->tag() == litehtml::_html_ ||
                         element->tag() == litehtml::_body_;
  if (!empty && !root_like &&
      !(x >= placement.x && y >= placement.y &&
        x < placement.x + placement.width &&
        y < placement.y + placement.height)) {
    return false;
  }
  for (const auto& child : element->children()) {
    if (DeepestChildAtPoint(child, x, y, action)) {
      return true;
    }
  }
  if (placement.width > 0 && placement.height > 0 && x >= placement.x &&
      y >= placement.y && x < placement.x + placement.width &&
      y < placement.y + placement.height) {
    return action(element);
  }
  return false;
}

litehtml::element::ptr ElementWithIdOrName(const litehtml::element::ptr& root,
                                           const std::string& id) {
  if (!root) {
    return {};
  }
  std::vector<litehtml::element::ptr> pending;
  pending.push_back(root);
  while (!pending.empty()) {
    litehtml::element::ptr element = pending.back();
    pending.pop_back();
    if (!element) {
      continue;
    }
    if (element->get_attr("id") != nullptr &&
        std::string(element->get_attr("id")) == id) {
      return element;
    }
    if (element->get_attr("name") != nullptr &&
        std::string(element->get_attr("name")) == id) {
      return element;
    }
    for (const auto& child : element->children()) {
      pending.push_back(child);
    }
  }
  return {};
}

}  // namespace

struct lp_document {
  lp_callbacks callbacks{};
  std::unique_ptr<BridgeContainer> container;
  litehtml::document::ptr document;
  int viewport_width = 0;
  int viewport_height = 0;
  int width = 0;
  int height = 0;
  std::string base_url;
};

extern "C" {

LP_API lp_document* lp_document_create(const char* html, const char* base_url,
                                       int viewport_width, int viewport_height,
                                       const lp_callbacks* callbacks) {
  if (html == nullptr || callbacks == nullptr) {
    return nullptr;
  }
  auto* out = new lp_document();
  out->callbacks = *callbacks;
  out->container = std::make_unique<BridgeContainer>(*callbacks);
  out->container->set_viewport(viewport_width, viewport_height);
  out->viewport_width = viewport_width;
  out->viewport_height = viewport_height;
  out->base_url = base_url != nullptr ? base_url : "";
  if (!out->base_url.empty()) {
    out->container->set_base_url(out->base_url.c_str());
  }
  out->document = litehtml::document::createFromString(
      html, out->container.get(), litehtml::master_css, "");
  if (!out->document) {
    delete out;
    return nullptr;
  }
  out->document->render(viewport_width);
  out->width = out->document->width();
  out->height = out->document->height();
  return out;
}

LP_API void lp_document_destroy(lp_document* doc) {
  delete doc;
}

LP_API int lp_document_layout(lp_document* doc, int width, int height) {
  if (doc == nullptr || !doc->document) {
    return 0;
  }
  doc->viewport_width = width;
  doc->viewport_height = height;
  doc->container->set_viewport(width, height);
  doc->document->render(width);
  doc->width = doc->document->width();
  doc->height = doc->document->height();
  return doc->height;
}

LP_API int lp_document_width(lp_document* doc) { return doc ? doc->width : 0; }
LP_API int lp_document_height(lp_document* doc) { return doc ? doc->height : 0; }

LP_API void lp_document_draw(lp_document* doc, int scroll_x, int scroll_y,
                             lp_rect clip) {
  if (doc == nullptr || !doc->document) {
    return;
  }
  litehtml::position clip_pos(clip.x, clip.y, clip.width, clip.height);
  doc->document->draw(
      reinterpret_cast<litehtml::uint_ptr>(doc->container.get()), -scroll_x,
      -scroll_y, &clip_pos);
}

LP_API int lp_document_anchor_y(lp_document* doc, const char* name) {
  if (doc == nullptr || !doc->document || name == nullptr) {
    return -1;
  }
  litehtml::element::ptr element =
      ElementWithIdOrName(doc->document->root(), name);
  if (!element) {
    std::string lower(name);
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) {
                     return static_cast<char>(tolower(c));
                   });
    element = ElementWithIdOrName(doc->document->root(), lower);
  }
  while (element) {
    if (element->get_placement().y > 0) {
      return static_cast<int>(element->get_placement().y);
    }
    element = element->parent();
  }
  return 0;
}

LP_API int lp_document_link_at(lp_document* doc, int doc_x, int doc_y,
                               int client_x, int client_y, char* out,
                               int out_capacity) {
  (void)client_x;
  (void)client_y;
  if (doc == nullptr || !doc->document || out == nullptr ||
      out_capacity <= 0) {
    return 0;
  }
  const char* href = nullptr;
  DeepestChildAtPoint(
      doc->document->root(), doc_x, doc_y,
      [&href](const litehtml::element::ptr& element) {
        for (litehtml::element::ptr current = element; current;
             current = current->parent()) {
          if (current->tag() == litehtml::_a_) {
            href = current->get_attr("href");
            return href != nullptr;
          }
        }
        return false;
      });
  if (href == nullptr) {
    return 0;
  }
  const std::string resolved = ResolveUrl(href, doc->base_url);
  const int len = std::min(static_cast<int>(resolved.size()), out_capacity - 1);
  std::memcpy(out, resolved.data(), static_cast<std::size_t>(len));
  out[len] = '\0';
  return 1;
}

LP_API void lp_document_mouse_down(lp_document* doc, int doc_x, int doc_y,
                                   int client_x, int client_y) {
  if (doc == nullptr || !doc->document) {
    return;
  }
  litehtml::position::vector redraw;
  doc->document->on_lbutton_down(doc_x, doc_y, client_x, client_y, redraw);
}

LP_API void lp_document_mouse_move(lp_document* doc, int doc_x, int doc_y,
                                   int client_x, int client_y) {
  if (doc == nullptr || !doc->document) {
    return;
  }
  litehtml::position::vector redraw;
  doc->document->on_mouse_over(doc_x, doc_y, client_x, client_y, redraw);
}

LP_API void lp_document_mouse_up(lp_document* doc, int doc_x, int doc_y,
                                 int client_x, int client_y) {
  if (doc == nullptr || !doc->document) {
    return;
  }
  litehtml::position::vector redraw;
  doc->document->on_lbutton_up(doc_x, doc_y, client_x, client_y, redraw);
}

LP_API void lp_document_mouse_leave(lp_document* doc) {
  if (doc == nullptr || !doc->document) {
    return;
  }
  litehtml::position::vector redraw;
  doc->document->on_mouse_leave(redraw);
}

}  // extern "C"
