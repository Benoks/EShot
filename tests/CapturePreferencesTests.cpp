#include <QtTest>
#include <QImageReader>

#include "capture/AnnotationPreferences.h"
#include "capture/ScreenshotFile.h"
#include "core/TemporaryImage.h"
#include "core/ComponentPaths.h"
#include "ui/MicrophoneSelector.h"

class CapturePreferencesTests : public QObject
{
    Q_OBJECT

private slots:
    void onlyPortableDrawingPreferencesRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("annotations.ini"), QSettings::IniFormat);
        QVERIFY(!AnnotationPreferences::toJson(settings).contains("annotationText/color"));
        const QVariantMap style{
            {"annotationPenWidth", 11}, {"shapeFill", true}, {"blurIntensity", 32},
            {"counterStartValue", 55}, {"counterSize", 46},
            {"annotationText/fontFamily", "Inter"}, {"annotationText/fontSize", 23},
            {"annotationText/bold", false}, {"annotationText/background", 2},
            {"annotationText/color", "#80aa11cc"}
        };
        for (auto it = style.cbegin(); it != style.cend(); ++it)
            settings.setValue(it.key(), it.value());
        settings.setValue("annotationText/content", "private");
        settings.setValue("annotationRecentColors", "#ff0099");
        const auto json = AnnotationPreferences::toJson(settings);
        QCOMPARE(json.toVariantMap().size(), style.size());
        QCOMPARE(AnnotationPreferences::validated(json), style);

        const QJsonObject invalid{
            {"counterSize", 97}, {"annotationPenWidth", 1.5}, {"annotationText/fontSize", "42"},
            {"annotationText/color", "invalid"}, {"annotationText/background", -1}, {"shapeFill", 0},
            {"autoStart", true}, {"annotationText/content", "private"}, {"counterStartValue", 8}
        };
        const auto pending = AnnotationPreferences::validated(invalid);
        QCOMPARE(pending.size(), 1);
        const auto merged = AnnotationPreferences::toJson(settings, pending);
        QCOMPARE(merged.value("counterStartValue").toInt(), 8);
        QCOMPARE(merged.value("counterSize").toInt(), 46);
        QCOMPARE(settings.value("counterStartValue").toInt(), 55);
    }

    void inheritedAndExplicitFolders()
    {
        using namespace ComponentPaths;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("preferences.ini"), QSettings::IniFormat);
        QCOMPARE(outputDirectory(settings, Output::Video), defaultVideoDirectory());
        QCOMPARE(outputDirectory(settings, Output::Screenshot),
                 QDir(defaultSaveDirectory()).filePath("Screenshots"));
        settings.setValue("savePath", dir.path());
        for (const auto type : {Output::Screenshot, Output::Gif, Output::Video}) {
            QCOMPARE(outputDirectory(settings, type), dir.path());
            QVERIFY(outputPreference(settings, type).isEmpty());
        }
        settings.setValue("gifSavePath", dir.filePath("gifs"));
        QCOMPARE(outputDirectory(settings, Output::Gif), dir.filePath("gifs"));
        QCOMPARE(outputDirectory(settings, Output::Video), dir.path());
        settings.setValue("gifSavePath", QString());
        QCOMPARE(outputDirectory(settings, Output::Gif), dir.path());
    }

    void saveUsesExplicitExtensionAndPreservesExistingFileOnFailure()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QPixmap image(32, 32);
        image.fill(Qt::red);
        const QString path = dir.filePath("çekim.JpG");
        QVERIFY(ScreenshotFile::write(image, path, "PNG", 90));
        QCOMPARE(QImageReader::imageFormat(path), QByteArray("jpeg"));
        QVERIFY(!ScreenshotFile::write({}, path, "PNG", 90));
        QCOMPARE(QImageReader::imageFormat(path), QByteArray("jpeg"));
        QFile unrelated(dir.filePath("notes.txt"));
        QVERIFY(unrelated.open(QIODevice::WriteOnly));
        unrelated.write("original");
        unrelated.close();
        QVERIFY(!ScreenshotFile::write(image, unrelated.fileName(), "PNG", 90));
        QVERIFY(unrelated.open(QIODevice::ReadOnly));
        QCOMPARE(unrelated.readAll(), QByteArray("original"));
        const QString bmp = dir.filePath("test.bmp");
        QVERIFY(ScreenshotFile::write(image, bmp, "JPEG", 90));
        QCOMPARE(QImageReader::imageFormat(bmp), QByteArray("bmp"));
    }

    void temporaryImagesArePrivateAndOwnedByTheirReaders()
    {
        QPixmap image(32, 32);
        image.fill(Qt::green);
        const QString pattern = QStringLiteral("eshot_ocr_XXXXXX.png");
        auto file = saveTemporaryImage(image, pattern, "PNG");
        QVERIFY(file);
        const QString path = file->fileName();
        QCOMPARE(QImageReader::imageFormat(path), QByteArray("png"));
#ifdef Q_OS_UNIX
        QVERIFY(!(QFile::permissions(path) & (QFile::ReadGroup | QFile::ReadOther
                                                | QFile::WriteGroup | QFile::WriteOther)));
#endif
        auto second = saveTemporaryImage(image, pattern, "PNG");
        QVERIFY(second && second->fileName() != path);
        auto reader = file;
        file.reset();
        QVERIFY(QFileInfo::exists(path));
        reader.reset();
        QVERIFY(!QFileInfo::exists(path));
        QVERIFY(second->exists());
        QVERIFY(!saveTemporaryImage(QImage(), pattern, "PNG"));
    }

    void missingMicrophoneSurvivesRefreshAndReconnection()
    {
        QComboBox combo;
        QSignalSpy changed(&combo, &QComboBox::currentIndexChanged);
        const QString saved = QStringLiteral("usb-mic");
        MicrophoneSelector::populate(&combo, {}, saved);
        QCOMPARE(combo.currentData().toString(), saved);
        MicrophoneSelector::populate(&combo, {{"Headset", saved}}, combo.currentData().toString());
        QCOMPARE(combo.currentText(), QStringLiteral("Headset"));
        QCOMPARE(combo.count(), 2);
        MicrophoneSelector::populate(&combo, {}, combo.currentData().toString());
        QCOMPARE(combo.currentData().toString(), saved);
        QCOMPARE(changed.count(), 0);
        MicrophoneSelector::select(&combo, "default");
        MicrophoneSelector::populate(&combo, {{"Headset", saved}}, combo.currentData().toString());
        QCOMPARE(combo.currentData().toString(), QStringLiteral("default"));
    }
};

QTEST_MAIN(CapturePreferencesTests)
#include "CapturePreferencesTests.moc"
