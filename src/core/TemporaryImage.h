#pragma once

#include <QDir>
#include <QSharedPointer>
#include <QTemporaryFile>

// QTemporaryFile creates the image exclusively, owner-only on Unix. Keep a
// reference through every OCR pass or network reader, including cancellation.
template<class Image>
QSharedPointer<QTemporaryFile> saveTemporaryImage(const Image &image, const QString &nameTemplate,
                                                  const char *format, int quality = -1)
{
    auto file = QSharedPointer<QTemporaryFile>::create(QDir::temp().filePath(nameTemplate));
    if (image.isNull() || !file->open() || !image.save(file.data(), format, quality)
        || !file->flush() || file->fileName().isEmpty())
        return {};
    file->close();
    return file;
}
