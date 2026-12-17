#ifndef QLITEMD_LITEHTML_GPUI_BRIDGE_H_
#define QLITEMD_LITEHTML_GPUI_BRIDGE_H_

#include <stdint.h>

#if defined(_WIN32)
#define LP_API __declspec(dllexport)
#else
#define LP_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct lp_font_desc {
  const char* family;  // UTF-8 CSS family list
  int size_px;
  int weight;          // CSS font-weight, 100..900
  int italic;          // 0/1
  int decoration;      // bit 1 underline, 2 overline, 4 line-through
} lp_font_desc;

typedef struct lp_font_metrics {
  int font_size;
  int height;
  int ascent;
  int descent;
  int x_height;
  int sub_shift;
  int super_shift;
} lp_font_metrics;

typedef struct lp_rect {
  int x;
  int y;
  int width;
  int height;
} lp_rect;

typedef struct lp_corners {
  int top_left;
  int top_right;
  int bottom_right;
  int bottom_left;
} lp_corners;

typedef struct lp_border_side {
  int width;
  uint32_t rgba;  // 0xRRGGBBAA
  int style;      // litehtml::border_style
} lp_border_side;

typedef struct lp_callbacks {
  void* user;

  // Fonts: create_font returns an opaque handle owned by the host and must
  // fill metrics.
  uintptr_t (*create_font)(void* user, const lp_font_desc* desc,
                           lp_font_metrics* metrics);
  void (*delete_font)(void* user, uintptr_t font);
  int (*text_width)(void* user, const char* text, uintptr_t font);

  // Drawing callbacks. Coordinates are document pixels; the bridge applies
  // the scroll offset before calling back.
  void (*draw_text)(void* user, const char* text, uintptr_t font,
                    uint32_t rgba, lp_rect rect);
  void (*draw_solid_fill)(void* user, lp_rect rect, lp_rect clip,
                          uint32_t rgba, lp_corners radii);
  // sides order: left, top, right, bottom
  void (*draw_borders)(void* user, lp_rect rect, const lp_border_side* sides,
                       lp_corners radii, int root);
  void (*draw_image)(void* user, const char* src, const char* base_url,
                     lp_rect rect, lp_rect clip, lp_corners radii);
  void (*draw_list_marker)(void* user, int marker_type, uint32_t rgba,
                           lp_rect rect, uintptr_t font, int index,
                           const char* image, const char* image_base_url);

  void (*push_clip)(void* user, lp_rect rect, lp_corners radii);
  void (*pop_clip)(void* user);

  // Images: get_image_size returns 1 and fills width/height on success.
  int (*get_image_size)(void* user, const char* src, const char* base_url,
                        int* out_width, int* out_height);
  void (*load_image)(void* user, const char* src, const char* base_url,
                     int redraw_on_ready);

  void (*set_cursor)(void* user, const char* cursor);
  void (*anchor_click)(void* user, const char* url);
  const char* (*load_css)(void* user, const char* url, const char* base_url);
  void (*free_css)(void* user, const char* css);
} lp_callbacks;

typedef struct lp_document lp_document;

// viewport_width/height are the initial client size used by the first
// layout; height only matters for percentage heights.
LP_API lp_document* lp_document_create(const char* html, const char* base_url,
                                       int viewport_width, int viewport_height,
                                       const lp_callbacks* callbacks);
LP_API void lp_document_destroy(lp_document* doc);

// Re-layout at the given width; returns the document height.
LP_API int lp_document_layout(lp_document* doc, int width, int height);
LP_API int lp_document_width(lp_document* doc);
LP_API int lp_document_height(lp_document* doc);

// Draw the visible region. scroll_x/scroll_y are document scroll offsets;
// the clip rect is in viewport coordinates.
LP_API void lp_document_draw(lp_document* doc, int scroll_x, int scroll_y,
                             lp_rect clip);
LP_API int lp_document_anchor_y(lp_document* doc, const char* name);

// Hit-testing and mouse input in document coordinates. link_at writes the
// resolved href into out and returns 1 when a link was hit.
LP_API int lp_document_link_at(lp_document* doc, int doc_x, int doc_y,
                               int client_x, int client_y, char* out,
                               int out_capacity);
LP_API void lp_document_mouse_down(lp_document* doc, int doc_x, int doc_y,
                                   int client_x, int client_y);
LP_API void lp_document_mouse_move(lp_document* doc, int doc_x, int doc_y,
                                   int client_x, int client_y);
LP_API void lp_document_mouse_up(lp_document* doc, int doc_x, int doc_y,
                                 int client_x, int client_y);
LP_API void lp_document_mouse_leave(lp_document* doc);

#ifdef __cplusplus
}
#endif

#endif  // QLITEMD_LITEHTML_GPUI_BRIDGE_H_
