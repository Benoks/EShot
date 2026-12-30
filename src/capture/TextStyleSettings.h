#pragma once

#include "annotation/AnnotationEngine.h"

#include <QSettings>

namespace TextStyleSettings {

inline AnnotationEngine::TextStyle read(const QSettings &settings, const QColor &fallbackColor)
{
    AnnotationEngine::TextStyle style;
    style.fontFamily = settings.value("annotationText/fontFamily").toString().trimmed();
    if (style.fontFamily.isEmpty())
        style.fontFamily = QStringLiteral("Segoe UI");
    const int size = settings.value("annotationText/fontSize").toInt();
    if (size >= 8 && size <= 72)
        style.fontSize = size;
    style.bold = settings.value("annotationText/bold", style.bold).toBool();
    const int background = settings.value("annotationText/background").toInt();
    if (background >= AnnotationEngine::TextBox && background <= AnnotationEngine::TextOutline)
        style.background = static_cast<AnnotationEngine::TextBackground>(background);
    style.color = QColor(settings.value("annotationText/color").toString());
    if (!style.color.isValid())
        style.color = fallbackColor;
    return style;
}

inline void write(QSettings &settings, const AnnotationEngine::TextStyle &style)
{
    settings.setValue("annotationText/fontFamily", style.fontFamily);
    settings.setValue("annotationText/fontSize", style.fontSize);
    settings.setValue("annotationText/bold", style.bold);
    settings.setValue("annotationText/background", int(style.background));
    settings.setValue("annotationText/color", style.color.name(QColor::HexArgb));
}

} // namespace TextStyleSettings
