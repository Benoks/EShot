#pragma once

#include "TextStyleSettings.h"
#include "annotation/CounterGeometry.h"
#include <QJsonObject>

namespace AnnotationPreferences {

// Only portable drawing preferences belong here. Never export arbitrary
// settings keys, recent colours, text content or capture coordinates.
inline QVariantMap validated(const QJsonObject &values)
{
    QVariantMap result;
    auto integer = [&](const QString &key, int low, int high) {
        const int value = values.value(key).toInt(low - 1);
        if (value >= low && value <= high)
            result.insert(key, value);
    };
    integer("annotationPenWidth", 1, 20);
    integer("blurIntensity", 4, 64);
    integer("counterStartValue", CounterGeometry::MinStartValue, CounterGeometry::MaxStartValue);
    integer("counterSize", CounterGeometry::MinDiameter, CounterGeometry::MaxDiameter);
    integer("annotationText/fontSize", 8, 72);
    integer("annotationText/background", AnnotationEngine::TextBox, AnnotationEngine::TextOutline);
    for (const auto &key : {"shapeFill", "annotationText/bold"}) {
        if (values.value(key).isBool())
            result.insert(key, values.value(key).toBool());
    }
    const QString family = values.value("annotationText/fontFamily").toString().trimmed();
    if (!family.isEmpty() && family.size() <= 256)
        result.insert("annotationText/fontFamily", family);
    const QColor color(values.value("annotationText/color").toString());
    if (color.isValid())
        result.insert("annotationText/color", color.name(QColor::HexArgb));
    return result;
}

inline QJsonObject toJson(const QSettings &settings, const QVariantMap &pending = {})
{
    const auto text = TextStyleSettings::read(settings, QColor());
    QJsonObject values{
        {"annotationPenWidth", settings.value("annotationPenWidth", 3).toInt()},
        {"blurIntensity", settings.value("blurIntensity", 16).toInt()},
        {"shapeFill", settings.value("shapeFill", false).toBool()},
        {"counterStartValue", settings.value("counterStartValue", CounterGeometry::MinStartValue).toInt()},
        {"counterSize", settings.value("counterSize", CounterGeometry::DefaultDiameter).toInt()},
        {"annotationText/fontFamily", text.fontFamily},
        {"annotationText/fontSize", text.fontSize},
        {"annotationText/bold", text.bold},
        {"annotationText/background", int(text.background)}
    };
    if (text.color.isValid())
        values.insert("annotationText/color", text.color.name(QColor::HexArgb));
    for (auto it = pending.cbegin(); it != pending.cend(); ++it)
        values.insert(it.key(), QJsonValue::fromVariant(it.value()));
    return QJsonObject::fromVariantMap(validated(values));
}

} // namespace AnnotationPreferences
