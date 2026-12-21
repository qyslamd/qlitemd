#ifndef FILE_MARKDOWN_RENDER_KEYS_H_
#define FILE_MARKDOWN_RENDER_KEYS_H_

#include <QColor>
#include <QString>

#include "markdown_types.h"

// Token/cache key helpers for formula and Mermaid assets. Version changes of
// the core payloads/backends are covered by MdHtmlBuildFingerprint() in
// MakeRenderCacheKey, not duplicated here.
QString FormulaBackendToken(MarkdownFormulaBackend backend);
QString MermaidBackendToken(MarkdownMermaidBackend backend);

QString FormulaRenderKey(
    const QString& tex, bool display, const QColor& color,
    MarkdownFormulaBackend backend = MarkdownFormulaBackend::kAuto);

QString MermaidRenderVariant(
    MarkdownTheme theme,
    MarkdownMermaidBackend backend = MarkdownMermaidBackend::kAuto);
QString MermaidRenderKey(
    const QString& code, MarkdownTheme theme,
    MarkdownMermaidBackend backend = MarkdownMermaidBackend::kAuto);

QString MermaidFontFamily();
QString FontFingerprint();

#endif  // FILE_MARKDOWN_RENDER_KEYS_H_
