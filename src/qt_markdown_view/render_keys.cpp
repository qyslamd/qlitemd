#include "render_keys.h"

#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>

#include "qt_md_font_metrics.h"

QString FormulaBackendToken(MarkdownFormulaBackend backend) {
  switch (backend) {
    case MarkdownFormulaBackend::kNative:
      return QStringLiteral("ratex");
    case MarkdownFormulaBackend::kQuickjs:
      return QStringLiteral("quickjs");
    case MarkdownFormulaBackend::kAuto:
      break;
  }
  return QStringLiteral("auto");
}

QString MermaidBackendToken(MarkdownMermaidBackend backend) {
  switch (backend) {
    case MarkdownMermaidBackend::kNative:
      return QStringLiteral("merman");
    case MarkdownMermaidBackend::kQuickjs:
      return QStringLiteral("quickjs");
    case MarkdownMermaidBackend::kAuto:
      break;
  }
  return QStringLiteral("auto");
}

QString FormulaRenderKey(const QString& tex, bool display, const QColor& color,
                         MarkdownFormulaBackend backend) {
  const QString normalized = tex.trimmed();
  const QString variant =
      color.isValid() ? color.name() : QStringLiteral("legacy");
  return (display ? QStringLiteral("D") : QStringLiteral("I")) + variant +
         QLatin1Char('|') + FormulaBackendToken(backend) + QLatin1Char('|') +
         normalized;
}

QString MermaidFontFamily() {
  static const QString family = PickCjkFamily();
  return family;
}

QString FontFingerprint() {
  if (qGuiApp == nullptr) {
    return QStringLiteral("no-gui");
  }
  static const QString fingerprint = [] {
    const QString family = MermaidFontFamily();
    QFont font(family.isEmpty() ? QStringLiteral("sans-serif") : family);
    font.setPixelSize(16);
    const QFontMetricsF metrics(font);
    return QStringLiteral("%1:%2:%3:%4")
        .arg(family)
        .arg(qRound(metrics.ascent() * 100.0))
        .arg(qRound(metrics.descent() * 100.0))
        .arg(qRound(metrics.horizontalAdvance(QStringLiteral("中A")) * 100.0));
  }();
  return fingerprint;
}

QString MermaidRenderVariant(MarkdownTheme theme,
                             MarkdownMermaidBackend backend) {
  const QString theme_name = theme == MarkdownTheme::Dark
                                 ? QStringLiteral("dark")
                                 : QStringLiteral("default");
  return theme_name + QLatin1Char('|') + FontFingerprint() + QLatin1Char('|') +
         MermaidBackendToken(backend);
}

QString MermaidRenderKey(const QString& code, MarkdownTheme theme,
                         MarkdownMermaidBackend backend) {
  return MermaidRenderVariant(theme, backend) + QLatin1Char('|') + code;
}
