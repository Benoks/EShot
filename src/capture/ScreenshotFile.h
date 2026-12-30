#pragma once

#include "core/TranslationManager.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QPixmap>
#include <QSaveFile>

namespace ScreenshotFile {

inline QString formatForPath(const QString &path, const QString &fallback)
{
    const QString suffix = QFileInfo(path).suffix().toUpper();
    if (suffix == "JPG" || suffix == "JPEG")
        return QStringLiteral("JPEG");
    if (suffix == "PNG" || suffix == "BMP")
        return suffix;
    // Never overwrite an unrelated file with image data under a different suffix.
    return suffix.isEmpty() ? fallback : QString();
}

inline bool write(const QPixmap &pixmap, const QString &path, const QString &fallback, int quality)
{
    const QString format = formatForPath(path, fallback);
    if (format.isEmpty() || pixmap.isNull())
        return false;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly)
        && pixmap.save(&file, format.toLatin1().constData(), format == "JPEG" ? quality : -1)
        && file.commit();
}

inline QString choosePath(QWidget *parent, const QString &directory, const QString &baseName,
                          const QString &format)
{
    QFileDialog dialog(parent, TranslationManager::pinnedSave(), directory);
    dialog.setProperty("eshotCaptureDialog", true);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    const QStringList filters = {QStringLiteral("PNG (*.png)"), QStringLiteral("JPEG (*.jpg *.jpeg)"),
                                 QStringLiteral("BMP (*.bmp)")};
    dialog.setNameFilters(filters);
    const auto setSuffix = [&dialog](const QString &filter) {
        dialog.setDefaultSuffix(filter.startsWith("JPEG") ? QStringLiteral("jpg")
                                : filter.startsWith("BMP") ? QStringLiteral("bmp") : QStringLiteral("png"));
    };
    QObject::connect(&dialog, &QFileDialog::filterSelected, &dialog, setSuffix);
    const QString filter = filters.at(format == "JPEG" ? 1 : format == "BMP" ? 2 : 0);
    dialog.selectNameFilter(filter);
    setSuffix(filter);
    if (!baseName.isEmpty())
        dialog.selectFile(baseName);
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
        return {};
    return dialog.selectedFiles().first();
}

} // namespace ScreenshotFile
