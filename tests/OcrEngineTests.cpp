#include "core/OcrEngine.h"
#include "core/TemporaryImage.h"
#include "core/TranslationManager.h"

#include <QGuiApplication>
#include <QProcess>
#include <QTimer>
#include <QtTest>
#include <cstdio>

class OcrEngineTests : public QObject {
    Q_OBJECT

    static void prepare(OcrEngine &engine)
    {
        QImage input(8, 8, QImage::Format_RGB32);
        input.fill(Qt::white);
        engine.m_inputImage = saveTemporaryImage(input, QStringLiteral("eshot_test_XXXXXX.png"), "PNG");
        engine.m_executable = QCoreApplication::applicationFilePath();
    }

private slots:
    void detectsScriptThenRecognizes()
    {
        OcrEngine engine;
        prepare(engine);
        QVERIFY(engine.m_inputImage);
        QSignalSpy ready(&engine, &OcrEngine::textReady);
        QSignalSpy failed(&engine, &OcrEngine::failed);
        engine.startPass("osd", [&engine](const QString &script) {
            QCOMPARE(script, QStringLiteral("Latin"));
            engine.startPass("eng");
        });
        QCOMPARE(ready.size(), 0);
        QTRY_COMPARE(ready.size(), 1);
        QCOMPARE(ready.first().first().toString(), QStringLiteral("recognized"));
        QCOMPARE(failed.size(), 0);
        QVERIFY(!engine.m_inputImage);
        QVERIFY(!engine.m_proc);
    }

    void failedDetectionFallsBack_data()
    {
        QTest::addColumn<bool>("timeout");
        QTest::newRow("failed-start") << false;
        QTest::newRow("timeout") << true;
    }

    void failedDetectionFallsBack()
    {
        QFETCH(bool, timeout);
        OcrEngine engine;
        prepare(engine);
        if (!timeout)
            engine.m_executable += ".missing";
        QSignalSpy ready(&engine, &OcrEngine::textReady);
        QSignalSpy failed(&engine, &OcrEngine::failed);
        engine.startPass(timeout ? "stall" : "osd", [&engine](const QString &script) {
            QVERIFY(script.isEmpty());
            engine.m_executable = QCoreApplication::applicationFilePath();
            engine.startPass("eng");
        });
        if (timeout) {
            QTRY_VERIFY(engine.m_proc && engine.m_proc->state() == QProcess::Running);
            auto *timer = engine.m_proc->findChild<QTimer *>();
            QVERIFY(timer);
            timer->start(10);
        }
        QTRY_COMPARE(ready.size(), 1);
        QCOMPARE(failed.size(), 0);
    }

    void failedStartupReleasesInput()
    {
        OcrEngine engine;
        prepare(engine);
        engine.m_executable += ".missing";
        QSignalSpy failed(&engine, &OcrEngine::failed);
        engine.startPass("eng");
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(!engine.m_inputImage);
        QVERIFY(!engine.m_proc);
    }

    void timeoutAllowsRetry()
    {
        OcrEngine engine;
        prepare(engine);
        QSignalSpy ready(&engine, &OcrEngine::textReady);
        QSignalSpy failed(&engine, &OcrEngine::failed);
        engine.startPass("stall");
        QTRY_VERIFY(engine.m_proc && engine.m_proc->state() == QProcess::Running);
        auto *timer = engine.m_proc->findChild<QTimer *>();
        QVERIFY(timer);
        timer->start(10);
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), TranslationManager::tr("ocrErrorTimedOut"));
        QVERIFY(!engine.m_inputImage);
        prepare(engine);
        engine.startPass("eng");
        QTRY_COMPARE(ready.size(), 1);
        QCOMPARE(failed.size(), 1);
    }

    void closingDialogCancelsPendingPass()
    {
        QPointer<QProcess> process;
        QString path;
        {
            OcrEngine engine;
            prepare(engine);
            QVERIFY(engine.m_inputImage);
            path = engine.m_inputImage->fileName();
            engine.startPass("stall");
            process = engine.m_proc;
            QVERIFY(process);
        }
        QTRY_VERIFY(!process);
        QTRY_VERIFY(!QFileInfo::exists(path));
    }
};

// The child plays Tesseract so tests need neither a system OCR install nor real images.
int main(int argc, char **argv)
{
    if (argc >= 5 && QByteArray(argv[2]) == "stdout" && QByteArray(argv[3]) == "-l") {
        QCoreApplication child(argc, argv);
        if (!QFileInfo::exists(child.arguments().at(1)))
            return 1;
        const QByteArray language(argv[4]);
        if (language == "stall")
            QThread::sleep(10);
        std::puts(language == "osd" ? "Script: Latin" : "recognized");
        return 0;
    }
    QGuiApplication app(argc, argv);
    OcrEngineTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "OcrEngineTests.moc"
