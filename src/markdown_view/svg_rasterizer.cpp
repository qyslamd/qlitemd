#include "svg_rasterizer.h"

#include <utility>

#include <QPainter>
#include <QSvgRenderer>

#include "resvg.h"

namespace {

QByteArray Utf8(const QString& text) { return text.toUtf8(); }

struct ResvgOptionsCache {
  resvg_options* options = nullptr;
  QString family;

  ~ResvgOptionsCache() {
    if (options != nullptr) {
      resvg_options_destroy(options);
    }
  }
};

resvg_options* OptionsFor(const QString& cjk_family) {
  thread_local ResvgOptionsCache cache;
  if (cache.options != nullptr && cache.family == cjk_family) {
    return cache.options;
  }
  if (cache.options != nullptr) {
    resvg_options_destroy(cache.options);
    cache.options = nullptr;
  }
  cache.options = resvg_options_create();
  cache.family = cjk_family;
  resvg_options_load_system_fonts(cache.options);
  const QByteArray sans =
      Utf8(cjk_family.isEmpty() ? QStringLiteral("Arial") : cjk_family);
  resvg_options_set_sans_serif_family(cache.options, sans.constData());
  resvg_options_set_serif_family(cache.options, "Times New Roman");
  resvg_options_set_monospace_family(cache.options, "Consolas");
  return cache.options;
}

bool IntrinsicSizeWithResvg(const QByteArray& svg, const QString& cjk_family,
                            QSizeF* size, QString* error) {
  resvg_render_tree* tree = nullptr;
  const int32_t result = resvg_parse_tree_from_data(
      svg.constData(), static_cast<uintptr_t>(svg.size()),
      OptionsFor(cjk_family), &tree);
  if (result != 0 || tree == nullptr) {
    if (tree != nullptr) {
      resvg_tree_destroy(tree);
    }
    if (error != nullptr) {
      *error = QStringLiteral("resvg parse error %1").arg(result);
    }
    return false;
  }
  const resvg_size parsed = resvg_get_image_size(tree);
  resvg_tree_destroy(tree);
  *size = QSizeF(parsed.width, parsed.height);
  return size->width() > 0.0 && size->height() > 0.0;
}

bool IntrinsicSizeWithQtSvg(const QByteArray& svg, QSizeF* size,
                            QString* error) {
  QSvgRenderer renderer(svg);
  if (!renderer.isValid()) {
    if (error != nullptr) {
      *error = QStringLiteral("QSvgRenderer rejected the svg");
    }
    return false;
  }
  const QSize intrinsic = renderer.defaultSize();
  *size = QSizeF(intrinsic);
  return size->width() > 0.0 && size->height() > 0.0;
}

bool RasterizeWithResvg(const QByteArray& svg, const QSizeF& logical_size,
                        qreal scale, const QString& cjk_family, QImage* image,
                        QString* error) {
  const int width = qMax(1, qRound(logical_size.width() * scale));
  const int height = qMax(1, qRound(logical_size.height() * scale));
  resvg_render_tree* tree = nullptr;
  const int32_t result = resvg_parse_tree_from_data(
      svg.constData(), static_cast<uintptr_t>(svg.size()),
      OptionsFor(cjk_family), &tree);
  if (result != 0 || tree == nullptr) {
    if (tree != nullptr) {
      resvg_tree_destroy(tree);
    }
    if (error != nullptr) {
      *error = QStringLiteral("resvg parse error %1").arg(result);
    }
    return false;
  }
  QImage rendered(width, height, QImage::Format_RGBA8888_Premultiplied);
  rendered.fill(0);
  // SVG 的 width/height 可能带 pt/ex 等单位，resvg 的 intrinsic size 因此
  // 不等于 viewBox 尺寸；按 intrinsic 到目标位图的比值缩放，避免把
  // 公式/图表右侧裁掉。px 单位下该比值就是调用方传入的 scale。
  const resvg_size intrinsic = resvg_get_image_size(tree);
  if (intrinsic.width <= 0.0f || intrinsic.height <= 0.0f) {
    resvg_tree_destroy(tree);
    if (error != nullptr) {
      *error = QStringLiteral("resvg intrinsic size is empty");
    }
    return false;
  }
  resvg_transform transform = resvg_transform_identity();
  transform.a = static_cast<float>(width) / intrinsic.width;
  transform.d = static_cast<float>(height) / intrinsic.height;
  resvg_render(tree, transform, static_cast<uint32_t>(width),
               static_cast<uint32_t>(height),
               reinterpret_cast<char*>(rendered.bits()));
  resvg_tree_destroy(tree);
  *image = std::move(rendered);
  return true;
}

bool RasterizeWithQtSvg(const QByteArray& svg, const QSizeF& logical_size,
                        qreal scale, QImage* image, QString* error) {
  const int width = qMax(1, qRound(logical_size.width() * scale));
  const int height = qMax(1, qRound(logical_size.height() * scale));
  QSvgRenderer renderer(svg);
  if (!renderer.isValid()) {
    if (error != nullptr) {
      *error = QStringLiteral("QSvgRenderer rejected the svg");
    }
    return false;
  }
  QImage rendered(width, height, QImage::Format_ARGB32_Premultiplied);
  rendered.fill(Qt::transparent);
  QPainter painter(&rendered);
  renderer.render(&painter, QRectF(0.0, 0.0, width, height));
  painter.end();
  *image = std::move(rendered);
  return true;
}

}  // namespace

bool SvgIntrinsicSize(const QByteArray& svg, const QString& cjk_family,
                      QSizeF* size, QString* error,
                      MarkdownSvgBackend backend) {
  if (size == nullptr) {
    if (error != nullptr) {
      *error = QStringLiteral("null size output");
    }
    return false;
  }
  if (backend == MarkdownSvgBackend::kQtSvg) {
    return IntrinsicSizeWithQtSvg(svg, size, error);
  }
  return IntrinsicSizeWithResvg(svg, cjk_family, size, error);
}

bool RasterizeSvg(const QByteArray& svg, const QSizeF& logical_size,
                  qreal scale, const QString& cjk_family, QImage* image,
                  QString* error, MarkdownSvgBackend backend) {
  if (image == nullptr || logical_size.width() <= 0.0 ||
      logical_size.height() <= 0.0 || scale <= 0.0) {
    if (error != nullptr) {
      *error = QStringLiteral("invalid raster input");
    }
    return false;
  }
  if (backend == MarkdownSvgBackend::kQtSvg) {
    return RasterizeWithQtSvg(svg, logical_size, scale, image, error);
  }
  return RasterizeWithResvg(svg, logical_size, scale, cjk_family, image, error);
}
