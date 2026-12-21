#include "qt_md_font_metrics.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QStringList>

QString PickCjkFamily() {
  if (qGuiApp == nullptr) {
    return {};
  }
  const QStringList candidates = {
      QStringLiteral("Microsoft YaHei"),     // Windows
      QStringLiteral("Noto Sans CJK SC"),    // Linux
      QStringLiteral("Source Han Sans SC"),  // 思源黑体
      QStringLiteral("WenQuanYi Micro Hei"), QStringLiteral("SimHei"),
  };
  const QFontDatabase database;
  const QStringList families = database.families();
  for (const QString& name : candidates) {
    if (families.contains(name)) {
      return name;
    }
  }
  return {};
}

QtMdFontMetrics::QtMdFontMetrics()
    : cjk_family_(PickCjkFamily()), database_(QFontDatabase()) {
  const QString family =
      cjk_family_.isEmpty() ? QStringLiteral("sans-serif") : cjk_family_;
  QFont font(family);
  font.setPixelSize(16);
  const QFontMetricsF metrics(font);
  const QString fingerprint =
      QStringLiteral("%1:%2:%3:%4")
          .arg(family)
          .arg(qRound(metrics.ascent() * 100.0))
          .arg(qRound(metrics.descent() * 100.0))
          .arg(
              qRound(metrics.horizontalAdvance(QStringLiteral("中A")) * 100.0));
  fingerprint_ = fingerprint.toUtf8();
}

QString QtMdFontMetrics::ResolveFamily(const char* css_list) const {
  QStringList families = QString::fromUtf8(css_list != nullptr ? css_list : "")
                             .split(QLatin1Char(','));
  for (QString family : families) {
    family = family.trimmed();
    while (family.endsWith(QLatin1Char(';'))) {
      family.chop(1);
      family = family.trimmed();
    }
    if (family.size() >= 2 && ((family.startsWith(QLatin1Char('"')) &&
                                family.endsWith(QLatin1Char('"'))) ||
                               (family.startsWith(QLatin1Char('\'')) &&
                                family.endsWith(QLatin1Char('\''))))) {
      family = family.mid(1, family.size() - 2).trimmed();
    }
    if (family.compare(QLatin1String("sans-serif"), Qt::CaseInsensitive) == 0) {
      family = cjk_family_.isEmpty() ? QStringLiteral("Arial") : cjk_family_;
    } else if (family.compare(QLatin1String("serif"), Qt::CaseInsensitive) ==
               0) {
      family = QStringLiteral("Times New Roman");
    } else if (family.compare(QLatin1String("monospace"),
                              Qt::CaseInsensitive) == 0) {
      family = QStringLiteral("Consolas");
    }
    if (!family.isEmpty() && database_.hasFamily(family)) {
      return family;
    }
  }
  return cjk_family_.isEmpty() ? QStringLiteral("Arial") : cjk_family_;
}

int QtMdFontMetrics::ResolveFamilyCallback(void* user_data,
                                           const char* css_list, char* buffer,
                                           size_t buffer_size) {
  auto* metrics = static_cast<QtMdFontMetrics*>(user_data);
  if (metrics == nullptr || css_list == nullptr || buffer == nullptr ||
      buffer_size == 0) {
    return 0;
  }
  const QString family = metrics->ResolveFamily(css_list);
  const QByteArray utf8 = family.toUtf8();
  if (static_cast<size_t>(utf8.size()) + 1 > buffer_size) {
    return 0;
  }
  std::memcpy(buffer, utf8.constData(), static_cast<size_t>(utf8.size()) + 1);
  return 1;
}

int QtMdFontMetrics::MeasureTextCallback(void* user_data, const char* text,
                                         const char* family, double size_px,
                                         int weight, int italic, double* width,
                                         double* ascent, double* descent) {
  auto* metrics = static_cast<QtMdFontMetrics*>(user_data);
  if (metrics == nullptr || width == nullptr || ascent == nullptr ||
      descent == nullptr) {
    return 0;
  }
  const QString family_name =
      (family != nullptr && family[0] != '\0')
          ? QString::fromUtf8(family)
          : (metrics->cjk_family_.isEmpty() ? QStringLiteral("Arial")
                                            : metrics->cjk_family_);
  QFont qfont(family_name);
  qfont.setPixelSize(std::max(
      1, static_cast<int>(std::lround(size_px > 0.0 ? size_px : 16.0))));
  if (weight >= 600) {
    qfont.setWeight(QFont::Bold);
  }
  qfont.setItalic(italic != 0);
  const QFontMetricsF font_metrics(qfont);
  const QString text_q = QString::fromUtf8(text != nullptr ? text : "");
  *width = font_metrics.horizontalAdvance(text_q);
  *ascent = font_metrics.ascent();
  *descent = font_metrics.descent();
  return 1;
}

const char* QtMdFontMetrics::FingerprintCallback(void* user_data) {
  auto* metrics = static_cast<QtMdFontMetrics*>(user_data);
  return metrics != nullptr ? metrics->fingerprint_.constData() : nullptr;
}

void FillQtMdFontMetrics(QtMdFontMetrics* metrics, mdhtml_font_metrics* out) {
  if (out == nullptr) {
    return;
  }
  mdhtml_font_metrics_init(out);
  out->user_data = metrics;
  out->resolve_family = &QtMdFontMetrics::ResolveFamilyCallback;
  out->measure_text = &QtMdFontMetrics::MeasureTextCallback;
  out->fingerprint = &QtMdFontMetrics::FingerprintCallback;
}
