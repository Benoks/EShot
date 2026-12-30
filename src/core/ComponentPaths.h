#pragma once

#include <QString>
#include <QStringList>

class QSettings;

// Locations shared by the capture overlay, recorders, OCR and Settings.
namespace ComponentPaths {

// Default root for screenshots, GIFs and videos (~/Pictures/EShot).
QString defaultSaveDirectory();

// Default folder for videos when none is configured (~/Videos/EShot).
QString defaultVideoDirectory();

enum class Output { Screenshot, Gif, Video };
// Empty per-type preferences inherit the common directory. A custom wizard
// directory also takes precedence over missing per-type preferences.
QString outputPreference(const QSettings &settings, Output type);
QString outputDirectory(const QSettings &settings, Output type);

// Per-user folder for optional components (FFmpeg, Tesseract) downloaded when
// the install folder is not writable, e.g. an all-users install in Program Files.
QString userComponentsDirectory();

// Folders that may hold an optional component, in lookup order.
QStringList componentBaseDirectories();

// Where a new component download should be installed.
QString componentInstallDirectory();

// First existing <base>/<component> folder, or an empty string.
QString installedComponentDirectory(const QString &component);

// Bundled, downloaded or system FFmpeg executable.
QString ffmpegPath();

}
