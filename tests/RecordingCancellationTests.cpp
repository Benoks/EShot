#include <QtTest>
#include <QProcess>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QThreadPool>
#include <atomic>
#include <thread>

// Seed the encoder boundary without asking for screen/portal access. The
// cancellation implementation and process-finished handlers remain real.
#include "recording/ScreenRecorder.h"
#include "recording/VideoRecorder.h"
#include "recording/AudioDevices.h"

class RecordingCancellationTests : public QObject
{
    Q_OBJECT

    static QProcess *encoder(QObject *parent)
    {
        auto *process = new QProcess(parent);
        process->start(QCoreApplication::applicationFilePath(), {QStringLiteral("--encoder-child")});
        if (!process->waitForStarted())
            qFatal("Could not start encoder child");
        return process;
    }

private slots:
    void videoCancelCompletesAfterEncoderCleanup_data()
    {
        QTest::addColumn<bool>("portal");
        QTest::addColumn<bool>("starting");
        QTest::newRow("ffmpeg-running") << false << false;
        QTest::newRow("ffmpeg-starting") << false << true;
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
        QTest::newRow("portal-running") << true << false;
        QTest::newRow("portal-starting") << true << true;
#endif
    }

    void videoCancelCompletesAfterEncoderCleanup()
    {
        QFETCH(bool, portal);
        QFETCH(bool, starting);
        VideoRecorder recorder;
        QSignalSpy canceled(&recorder, &VideoRecorder::recordingCanceled);
        bool inactiveAtCompletion = false;
        connect(&recorder, &VideoRecorder::recordingCanceled, &recorder, [&]() {
            inactiveAtCompletion = !recorder.isRecording() && !recorder.isPaused()
                && !recorder.isFinalizing() && recorder.m_process == nullptr;
        });
        QSignalSpy started(&recorder, &VideoRecorder::recordingStarted);
        QSignalSpy saved(&recorder, &VideoRecorder::recordingStopped);
        QSignalSpy failed(&recorder, &VideoRecorder::recordingFailed);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile segment(dir.filePath(QStringLiteral(".eshot_segment_s_001.mp4")));
        QVERIFY(segment.open(QIODevice::WriteOnly));
        segment.close();
        recorder.m_segmentPath = segment.fileName();
        recorder.m_recording = !starting;
        recorder.m_starting = starting && !portal;
        recorder.m_gstStarting = starting && portal;
        if (portal) recorder.m_recording = true;
        recorder.m_usesGStreamer = portal;
        recorder.m_process = encoder(&recorder);
        connect(recorder.m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                &recorder, &VideoRecorder::onProcessFinished);
        recorder.cancel();
        // Progress already queued by the dying encoder must not restart UI.
        if (starting) {
            if (portal) recorder.onGstSegmentPlaying();
            else recorder.handleFfmpegLine(QStringLiteral("progress=continue"));
        }
        QTRY_COMPARE(canceled.count(), 1);
        QCOMPARE(started.count(), 0);
        QVERIFY(inactiveAtCompletion);
        QVERIFY(!segment.exists());
        QVERIFY(!recorder.isRecording());
        QVERIFY(!recorder.isPaused());
        QVERIFY(!recorder.isFinalizing());
        QVERIFY(recorder.m_process == nullptr);
        QCOMPARE(saved.count(), 0);
        QCOMPARE(failed.count(), 0);
        recorder.cancel();
        QCOMPARE(canceled.count(), 1);
    }

    void videoPausedCancelCompletesWithoutEncoder()
    {
        VideoRecorder recorder;
        QSignalSpy canceled(&recorder, &VideoRecorder::recordingCanceled);
        recorder.m_recording = true;
        recorder.m_paused = true;
        recorder.cancel();
        QCOMPARE(canceled.count(), 1);
        QVERIFY(!recorder.isRecording());
        QVERIFY(!recorder.isPaused());
    }

    void videoFinalizationCancelCompletes_data()
    {
        QTest::addColumn<bool>("mux");
        QTest::newRow("mux") << true;
        QTest::newRow("concat") << false;
    }

    void videoFinalizationCancelCompletes()
    {
        QFETCH(bool, mux);
        VideoRecorder recorder;
        QSignalSpy canceled(&recorder, &VideoRecorder::recordingCanceled);
        QTemporaryDir dir;
        recorder.m_outputPath = dir.filePath(QStringLiteral("discard.mp4"));
        QFile output(recorder.m_outputPath);
        QVERIFY(output.open(QIODevice::WriteOnly));
        output.write("partial recording");
        output.close();
        auto *process = encoder(&recorder);
        if (mux)
            recorder.m_muxProcess = process;
        else
            recorder.m_concatProcess = process;
        QVERIFY(recorder.isFinalizing());
        recorder.cancel();
        QCOMPARE(canceled.count(), 1);
        QVERIFY(!recorder.isRecording());
        QVERIFY(!recorder.isFinalizing());
        QVERIFY(!QFile::exists(recorder.m_outputPath));
        if (process->state() != QProcess::NotRunning)
            QVERIFY(process->waitForFinished(3000));
        recorder.cancel();
        QCOMPARE(canceled.count(), 1);
    }

    void gifFinalizationCancelCompletes()
    {
        ScreenRecorder recorder;
        QSignalSpy canceled(&recorder, &ScreenRecorder::recordingCanceled);
        auto *process = encoder(&recorder);
        recorder.m_conversionProcess = process;
        QVERIFY(recorder.isFinalizing());
        recorder.cancel();
        QCOMPARE(canceled.count(), 1);
        QVERIFY(!recorder.isRecording());
        QVERIFY(!recorder.isFinalizing());
        if (process->state() != QProcess::NotRunning)
            QVERIFY(process->waitForFinished(3000));
        recorder.cancel();
        QCOMPARE(canceled.count(), 1);
    }

    static void writeFile(const QString &path, const QByteArray &data)
    {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
            qFatal("Could not write %s", qPrintable(path));
    }

    static QByteArray readFile(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    static QByteArray loopbackWave(int bytes = 256)
    {
        const QByteArray pcm = QByteArray::fromHex("0100020080bb000000ee020004001000");
        return wavFileHeader(pcm, bytes) + QByteArray(bytes, 'a');
    }

    void failedStartReleasesPreparedSource()
    {
        VideoRecorder video;
        ScreenRecorder gif;
        video.m_preparedStream.pipewireFd = QSharedPointer<int>::create(-1);
        gif.m_preparedStream.pipewireFd = QSharedPointer<int>::create(-1);
        const QRect invalidRegion(0, 0, 2, 2);
        video.start(invalidRegion, 30, 0, 24, false, 0, {}, false, 0, {});
        gif.start(invalidRegion, 12, 0, 0, {});
        QVERIFY(!video.m_preparedStream.pipewireFd);
        QVERIFY(!gif.m_preparedStream.pipewireFd);
    }

#ifdef Q_OS_WIN
    void directShowScanIgnoresRetiredContextsAndReturnsOnce()
    {
        // The test executable supplies a synthetic FFmpeg device listing.
        const QString ffmpeg = QCoreApplication::applicationFilePath();
        int responses = 0;
        const auto receive = [&](const RecordingAudioDevices &result) {
            ++responses;
            QCOMPARE(result.dshow.size(), 1);
            QCOMPARE(result.dshow.first().name, QStringLiteral("Test microphone"));
        };
        QObject active;
        {
            QObject retired;
            requestRecordingAudioDevices(ffmpeg, false, &retired, receive);
            requestRecordingAudioDevices(ffmpeg, false, &active, receive);
            QCOMPARE(responses, 0);
        }
        QTRY_COMPARE(responses, 1);
        requestRecordingAudioDevices(ffmpeg, false, &active, receive);
        QCOMPARE(responses, 2); // Cache hit, with no background refresh.
    }
#elif defined(Q_OS_LINUX)
    void audioCheckCanBeCanceledAndRestarted()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        // No pactl in this PATH. The continuation cannot start a real
        // capture either, because the output parent is a regular file.
        const QByteArray path = qgetenv("PATH");
        const auto restore = qScopeGuard([path]() {
            QThreadPool::globalInstance()->waitForDone();
            qputenv("PATH", path);
        });
        QVERIFY(qputenv("PATH", dir.path().toUtf8()));
        const QString parent = dir.filePath(QStringLiteral("file"));
        writeFile(parent, "existing");
        VideoRecorder recorder;
        recorder.m_outputPath = parent;
        QSignalSpy canceled(&recorder, &VideoRecorder::recordingCanceled);
        QSignalSpy failed(&recorder, &VideoRecorder::recordingFailed);
        auto start = [&](const QString &leaf, int volume) {
            recorder.start(QRect(0, 0, 64, 64), 30, 0, 24, true, 0, {}, true, volume,
                           QStringLiteral("default"), parent + QLatin1Char('/') + leaf);
        };
        for (bool stop : {true, false}) {
            recorder.m_preparedStream.pipewireFd = QSharedPointer<int>::create(-1);
            start(QStringLiteral("aborted.mp4"), 80);
            QVERIFY(recorder.isRecording());
            QVERIFY(recorder.m_checkingAudio);
            if (stop)
                recorder.stop();
            else
                recorder.cancel();
            QVERIFY(!recorder.isRecording());
            QVERIFY(!recorder.m_preparedStream.pipewireFd);
            QCOMPARE(readFile(parent), QByteArray("existing"));
            QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        }
        QCOMPARE(canceled.count(), 2);
        QCOMPARE(failed.count(), 0);
        // Earlier results are still queued when a third request starts.
        recorder.m_preparedStream.pipewireFd = QSharedPointer<int>::create(-1);
        start(QStringLiteral("restart.mp4"), 80);
        QVERIFY(recorder.m_checkingAudio);
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(recorder.m_outputPath, parent + QStringLiteral("/restart.mp4"));
        QVERIFY(!recorder.m_preparedStream.pipewireFd);
        QVERIFY(!recorder.isRecording());
        QVERIFY(recorder.m_microphoneEnabled); // Failed discovery is not a missing device.
        start(QStringLiteral("silent.mp4"), 0);
        QCOMPARE(failed.count(), 2); // No asynchronous probe for muted inputs.
        QVERIFY(!recorder.m_checkingAudio);
    }
#endif

    void failedVideoConcatListKeepsAllPartsAndSystemAudio()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        VideoRecorder recorder;
        QSignalSpy failed(&recorder, &VideoRecorder::recordingFailed);
        recorder.m_outputPath = dir.filePath(QStringLiteral("out.mp4"));
        QVERIFY(recorder.m_workspace.create(recorder.m_outputPath));
        const QDir work(recorder.m_workspace.path());
        recorder.m_systemAudioLoopback = true;
        recorder.m_audioPath = work.filePath(QStringLiteral("capture.wav"));
        recorder.m_videoOnlyPath = work.filePath(QStringLiteral("video.mp4"));
        recorder.m_segmentStamp = QStringLiteral("s");
        recorder.m_segmentPaths = {recorder.m_videoOnlyPath, work.filePath(QStringLiteral("second.mp4"))};
        writeFile(recorder.m_segmentPaths.first(), "first");
        writeFile(recorder.m_segmentPaths.last(), "second");
        writeFile(recorder.m_audioPath, loopbackWave());
        QVERIFY(work.mkdir(QStringLiteral(".eshot_segments_s.txt")));
        recorder.finishRecording();
        QCOMPARE(failed.count(), 1);
        QVERIFY(!recorder.isRecording());
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out_part1.mp4"))), QByteArray("first"));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out_part2.mp4"))), QByteArray("second"));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out.wav"))), loopbackWave());
        QVERIFY(failed.first().first().toString().contains(QStringLiteral("out.wav")));
    }

    void failedGifConcatListKeepsAllParts()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ScreenRecorder recorder;
        QSignalSpy failed(&recorder, &ScreenRecorder::recordingFailed);
        recorder.m_outputPath = dir.filePath(QStringLiteral("out.gif"));
        QVERIFY(recorder.m_workspace.create(recorder.m_outputPath));
        const QDir work(recorder.m_workspace.path());
        recorder.m_portalVideoPath = work.filePath(QStringLiteral("video.mp4"));
        recorder.m_portalSegmentStamp = QStringLiteral("s");
        recorder.m_portalSegments = {recorder.m_portalVideoPath, work.filePath(QStringLiteral("second.mp4"))};
        writeFile(recorder.m_portalSegments.first(), "first");
        writeFile(recorder.m_portalSegments.last(), "second");
        QVERIFY(work.mkdir(QStringLiteral(".eshot_segments_s.txt")));
        recorder.finishPortalRecording();
        QCOMPARE(failed.count(), 1);
        if (!recorder.ffmpegPath().isEmpty())
            QVERIFY(failed.first().first().toString().startsWith(QStringLiteral("cannot open output:")));
        QVERIFY(!recorder.isRecording());
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out_part1.mp4"))), QByteArray("first"));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out_part2.mp4"))), QByteArray("second"));
    }

    void failedMuxPreservesAudioWithoutOverwritingFiles()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        VideoRecorder recorder;
        QSignalSpy saved(&recorder, &VideoRecorder::recordingStopped);
        recorder.m_outputPath = dir.filePath(QStringLiteral("out.mp4"));
        recorder.m_videoOnlyPath = dir.filePath(QStringLiteral(".video.mp4"));
        recorder.m_audioPath = dir.filePath(QStringLiteral(".audio.wav"));
        writeFile(recorder.m_videoOnlyPath, "video");
        writeFile(recorder.m_audioPath, loopbackWave());
        writeFile(dir.filePath(QStringLiteral("out.wav")), "existing");
        recorder.useVideoWithoutSystemAudio(QStringLiteral("mux failed"));
        QCOMPARE(saved.count(), 1);
        QCOMPARE(readFile(recorder.m_outputPath), QByteArray("video"));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out.wav"))), QByteArray("existing"));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out_2.wav"))), loopbackWave());
        QVERIFY(recorder.warnings().last().contains(QStringLiteral("out_2.wav")));
        recorder.m_audioPath = dir.filePath(QStringLiteral(".empty.wav"));
        writeFile(recorder.m_audioPath, loopbackWave(0));
        QVERIFY(recorder.keepSystemAudio().isEmpty());
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral(".empty.wav"))));
    }

    void gifWarnsOnlyWhenAPausedSegmentWasLostOrSalvaged_data()
    {
        QTest::addColumn<bool>("playable");
        QTest::addColumn<bool>("crashed");
        QTest::newRow("kept") << true << false;
        QTest::newRow("salvaged") << true << true;
        QTest::newRow("dropped") << false << true;
    }

    void gifWarnsOnlyWhenAPausedSegmentWasLostOrSalvaged()
    {
        QFETCH(bool, playable);
        QFETCH(bool, crashed);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ScreenRecorder recorder;
        recorder.m_process = encoder(&recorder);
        recorder.m_process->kill();
        QVERIFY(recorder.m_process->waitForFinished());
        recorder.m_recording = true;
        recorder.m_portalRecording = true;
        recorder.m_paused = true;
        recorder.m_portalSegmentPath = dir.filePath(QStringLiteral("segment.mp4"));
        writeFile(recorder.m_portalSegmentPath, playable
            ? QByteArray::fromHex("000000086d6f6f76000000096d646174ff") : QByteArray("broken"));
        recorder.handlePortalSegmentEnded(crashed ? 9 : 0,
            crashed ? QProcess::CrashExit : QProcess::NormalExit, {});
        QCOMPARE(recorder.warnings().size(), crashed ? 1 : 0);
        QCOMPARE(recorder.m_portalSegments.size(), playable ? 1 : 0);
    }

    // The quit watchdog destroys a recorder that is still finalizing; that
    // must keep the footage, not delete it like a cancel.
    void videoQuitDuringJoinKeepsTheParts()
    {
        QTemporaryDir dir;
        auto *recorder = new VideoRecorder;
        recorder->m_outputPath = dir.filePath(QStringLiteral("out.mp4"));
        const QString first = dir.filePath(QStringLiteral(".eshot_segment_s_000.mp4"));
        const QString second = dir.filePath(QStringLiteral(".eshot_segment_s_001.mp4"));
        writeFile(first, "first");
        writeFile(second, "second");
        writeFile(recorder->m_outputPath, "partial join");
        recorder->m_segmentPaths = {first, second};
        recorder->m_concatListPath = dir.filePath(QStringLiteral(".eshot_segments_s.txt"));
        writeFile(recorder->m_concatListPath, "list");
        recorder->m_concatProcess = encoder(recorder);
        delete recorder;
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out_part1.mp4"))), QByteArray("first"));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out_part2.mp4"))), QByteArray("second"));
        QVERIFY(!QFile::exists(first));
        QVERIFY(!QFile::exists(second));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("out.mp4"))));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral(".eshot_segments_s.txt"))));
    }

    void videoQuitDuringAudioMuxKeepsTheVideo()
    {
        QTemporaryDir dir;
        auto *recorder = new VideoRecorder;
        recorder->m_systemAudioLoopback = true;
        recorder->m_outputPath = dir.filePath(QStringLiteral("out.mp4"));
        recorder->m_videoOnlyPath = dir.filePath(QStringLiteral(".eshot_video_s.mp4"));
        recorder->m_audioPath = dir.filePath(QStringLiteral(".eshot_audio_s.wav"));
        writeFile(recorder->m_outputPath, "partial mux");
        writeFile(recorder->m_videoOnlyPath, "video");
        writeFile(recorder->m_audioPath, loopbackWave());
        recorder->m_muxProcess = encoder(recorder);
        delete recorder;
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out.mp4"))), QByteArray("video"));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out.wav"))), loopbackWave());
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral(".eshot_video_s.mp4"))));
    }

    void gifQuitDuringConversionKeepsTheVideo()
    {
        QTemporaryDir dir;
        auto *recorder = new ScreenRecorder;
        recorder->m_outputPath = dir.filePath(QStringLiteral("out.gif"));
        recorder->m_portalVideoPath = dir.filePath(QStringLiteral(".eshot_gif_s.mp4"));
        recorder->m_portalPalettePath = dir.filePath(QStringLiteral(".eshot_palette_s.png"));
        writeFile(recorder->m_outputPath, "partial gif");
        writeFile(recorder->m_portalVideoPath, "video");
        writeFile(recorder->m_portalPalettePath, "palette");
        recorder->m_portalSegments = {recorder->m_portalVideoPath};
        recorder->m_conversionProcess = encoder(recorder);
        delete recorder;
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out.mp4"))), QByteArray("video"));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("out.gif"))));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral(".eshot_gif_s.mp4"))));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral(".eshot_palette_s.png"))));
    }

    void gifCancelCompletesAfterCleanup()
    {
        ScreenRecorder recorder;
        QSignalSpy canceled(&recorder, &ScreenRecorder::recordingCanceled);
        QSignalSpy saved(&recorder, &ScreenRecorder::recordingStopped);
        QSignalSpy failed(&recorder, &ScreenRecorder::recordingFailed);
        recorder.m_recording = true;
        recorder.m_portalRecording = true;
        recorder.m_paused = true;
        auto *process = encoder(&recorder);
        recorder.m_process = process;
        connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                &recorder, &ScreenRecorder::onPortalProcessFinished);
        recorder.cancel();
        QCOMPARE(canceled.count(), 1);
        QVERIFY(!recorder.isRecording());
        QVERIFY(!recorder.isPaused());
        QVERIFY(!recorder.isFinalizing());
        QVERIFY(recorder.m_process == nullptr);
        if (process->state() != QProcess::NotRunning)
            QVERIFY(process->waitForFinished(3000));
        QCoreApplication::processEvents();
        QCOMPARE(saved.count(), 0);
        QCOMPARE(failed.count(), 0);
        recorder.cancel();
        QCOMPARE(canceled.count(), 1);
    }

    void videoStopDuringStartupIsASilentCancel_data()
    {
        QTest::addColumn<bool>("portal");
        QTest::addColumn<bool>("withProcess");
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
        QTest::newRow("portal-before-launch") << true << false;
        QTest::newRow("portal-before-playing") << true << true;
#endif
        QTest::newRow("ffmpeg-before-progress") << false << true;
    }

    void videoStopDuringStartupIsASilentCancel()
    {
        QFETCH(bool, portal);
        QFETCH(bool, withProcess);
        VideoRecorder recorder;
        QSignalSpy canceled(&recorder, &VideoRecorder::recordingCanceled);
        QSignalSpy failed(&recorder, &VideoRecorder::recordingFailed);
        QSignalSpy saved(&recorder, &VideoRecorder::recordingStopped);
        QTemporaryDir dir;
        recorder.m_outputPath = dir.filePath(QStringLiteral("out.mp4"));
        recorder.m_segmentPath = dir.filePath(QStringLiteral("segment.mp4"));
        recorder.m_usesGStreamer = portal;
        recorder.m_recording = portal;
        recorder.m_gstStarting = portal;
        recorder.m_starting = !portal;
        QProcess *process = nullptr;
        if (withProcess) {
            process = encoder(&recorder);
            recorder.m_process = process;
            connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                    &recorder, &VideoRecorder::onProcessFinished);
        }
        recorder.stop();
        // FFmpeg exits before it reports progress.
        if (!portal && process)
            process->kill();
        QTRY_COMPARE(canceled.count(), 1);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(saved.count(), 0);
        QVERIFY(!recorder.isRecording());
    }

    void gifStopDuringStartupIsASilentCancel()
    {
        ScreenRecorder recorder;
        QSignalSpy canceled(&recorder, &ScreenRecorder::recordingCanceled);
        QSignalSpy failed(&recorder, &ScreenRecorder::recordingFailed);
        recorder.m_recording = true;
        recorder.m_portalRecording = true;
        recorder.m_portalStarting = true;
        recorder.stop();
        QCOMPARE(canceled.count(), 1);
        QCOMPARE(failed.count(), 0);
        QVERIFY(!recorder.isRecording());
    }

};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--encoder-child")))
        return app.exec();
#ifdef Q_OS_WIN
    if (app.arguments().contains(QStringLiteral("-list_devices"))) {
        QTextStream(stderr) << "[dshow @ 000001] \"Test microphone\" (audio)\n";
        return 0;
    }
#endif
    RecordingCancellationTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "RecordingCancellationTests.moc"
