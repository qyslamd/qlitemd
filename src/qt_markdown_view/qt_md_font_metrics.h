#ifndef FILE_MD_VIEWER_QT_MD_FONT_METRICS_H_
#define FILE_MD_VIEWER_QT_MD_FONT_METRICS_H_

#include <QByteArray>
#include <QFontDatabase>
#include <QString>

#include "mdhtml_c.h"

// Picks a CJK-capable UI family on the GUI thread; shared by SVG rasterization
// and render cache keys.
QString PickCjkFamily();

// Qt-backed metrics for the mdhtml C ABI. A CJK-capable family is picked on
// the GUI thread, QFontMetricsF runs on whichever worker calls the callback,
// and the fingerprint stays stable for persistent cache keys.
class QtMdFontMetrics {
 public:
  // Must be constructed after QGuiApplication exists (GUI thread).
  QtMdFontMetrics();

  QString family() const { return cjk_family_; }
  QByteArray fingerprint() const { return fingerprint_; }
  QString ResolveFamily(const char* css_list) const;

  // C ABI callback implementations; user_data points at QtMdFontMetrics.
  static int ResolveFamilyCallback(void* user_data, const char* css_list,
                                   char* buffer, size_t buffer_size);
  static int MeasureTextCallback(void* user_data, const char* text,
                                 const char* family, double size_px, int weight,
                                 int italic, double* width, double* ascent,
                                 double* descent);
  static const char* FingerprintCallback(void* user_data);

 private:
  QString cjk_family_;
  QFontDatabase database_;
  QByteArray fingerprint_;
};

// Fills a C ABI metrics descriptor bound to a QtMdFontMetrics instance whose
// lifetime must exceed the pipeline using it.
void FillQtMdFontMetrics(QtMdFontMetrics* metrics, mdhtml_font_metrics* out);

#endif  // FILE_MD_VIEWER_QT_MD_FONT_METRICS_H_
