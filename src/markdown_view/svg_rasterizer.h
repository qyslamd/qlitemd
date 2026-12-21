#ifndef FILE_MARKDOWN_SVG_RASTERIZER_H_
#define FILE_MARKDOWN_SVG_RASTERIZER_H_

#include <QByteArray>
#include <QImage>
#include <QSizeF>
#include <QString>

#include "markdown_types.h"

// Rasterizes an SVG string into a premultiplied QImage. Both backends are
// always compiled in; the caller selects resvg (default) or QtSvg at runtime.
// logical_size is the CSS pixel size used by the surrounding HTML; scale is
// the supersampling factor chosen by the caller.
bool RasterizeSvg(const QByteArray& svg, const QSizeF& logical_size,
                  qreal scale, const QString& cjk_family, QImage* image,
                  QString* error,
                  MarkdownSvgBackend backend = MarkdownSvgBackend::kResvg);

// Reads the SVG's intrinsic size without rasterizing it.
bool SvgIntrinsicSize(const QByteArray& svg, const QString& cjk_family,
                      QSizeF* size, QString* error,
                      MarkdownSvgBackend backend = MarkdownSvgBackend::kResvg);

#endif  // FILE_MARKDOWN_SVG_RASTERIZER_H_
