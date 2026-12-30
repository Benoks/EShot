#include "ComponentPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace ComponentPaths {

QString defaultSaveDirectory()
{
    QString picturesPath = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (picturesPath.trimmed().isEmpty())
        picturesPath = QDir::homePath();
    return QDir(picturesPath).filePath(QStringLiteral("EShot"));
}

QString defaultVideoDirectory()
{
    const QString moviesPath = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (moviesPath.trimmed().isEmpty())
        return QDir(defaultSaveDirectory()).filePath(QStringLiteral("Videos"));
    return QDir(moviesPath).filePath(QStringLiteral("EShot"));
}

QString outputPreference(const QSettings &settings, Output type)
{
    const QString key = type == Output::Screenshot ? QStringLiteral("screenshotSavePath")
        : type == Output::Gif ? QStringLiteral("gifSavePath") : QStringLiteral("videoSavePath");
    if (settings.contains(key))
        return settings.value(key).toString().trimmed();
    const QString common = settings.value("savePath").toString().trimmed();
    const QDir root(defaultSaveDirectory());
    if (!common.isEmpty() && QDir(common) != root)
        return {};
    if (type == Output::Video)
        return defaultVideoDirectory();
    return root.filePath(type == Output::Gif ? QStringLiteral("GIFs") : QStringLiteral("Screenshots"));
}

QString outputDirectory(const QSettings &settings, Output type)
{
    const QString folder = outputPreference(settings, type);
    if (!folder.isEmpty())
        return folder;
    const QString common = settings.value("savePath").toString().trimmed();
    return common.isEmpty() ? defaultSaveDirectory() : common;
}

QString userComponentsDirectory()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))
        .filePath(QStringLiteral("EShot/components"));
}

QStringList componentBaseDirectories()
{
    return {QCoreApplication::applicationDirPath(), userComponentsDirectory()};
}

QString componentInstallDirectory()
{
    // QFileInfo::isWritable() ignores Windows ACLs, so probe with a real file.
    const QString appDir = QCoreApplication::applicationDirPath();
    QTemporaryFile probe(QDir(appDir).filePath(QStringLiteral(".eshot_write_probe_XXXXXX")));
    if (probe.open())
        return appDir;
    return userComponentsDirectory();
}

QString installedComponentDirectory(const QString &component)
{
    for (const QString &base : componentBaseDirectories()) {
        const QString dir = QDir(base).filePath(component);
        if (QFileInfo(dir).isDir())
            return dir;
    }
    return {};
}

QString ffmpegPath()
{
    QStringList candidates;
    for (const QString &base : componentBaseDirectories()) {
        candidates << QDir(base).filePath(QStringLiteral("ffmpeg/ffmpeg.exe"))
                   << QDir(base).filePath(QStringLiteral("ffmpeg.exe"));
#ifndef Q_OS_WIN
        candidates << QDir(base).filePath(QStringLiteral("ffmpeg/ffmpeg"))
                   << QDir(base).filePath(QStringLiteral("ffmpeg"));
#endif
    }
    const QString appDir = QCoreApplication::applicationDirPath();
    candidates << QDir(appDir).filePath(QStringLiteral("../third_party/ffmpeg/bin/ffmpeg.exe"));
#ifndef Q_OS_WIN
    candidates << QDir(appDir).filePath(QStringLiteral("../third_party/ffmpeg/bin/ffmpeg"));
#endif
#ifdef ESHOT_DEV_FFMPEG_FROM_CWD
    // Development only: a CLI launch from an arbitrary folder must never
    // pick up whatever ffmpeg binary that folder contains.
    candidates << QDir::current().filePath(QStringLiteral("third_party/ffmpeg/bin/ffmpeg.exe"));
#ifndef Q_OS_WIN
    candidates << QDir::current().filePath(QStringLiteral("third_party/ffmpeg/bin/ffmpeg"));
#endif
#endif
    for (const QString &path : candidates) {
        const QFileInfo info(path);
        if (info.exists() && info.isFile())
            return info.absoluteFilePath();
    }
    return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
}

}
