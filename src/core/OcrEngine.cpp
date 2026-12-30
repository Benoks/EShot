#include "OcrEngine.h"
#include "OcrLanguageSelector.h"
#include "ComponentPaths.h"
#include "TranslationManager.h"
#include <QProcess>
#include <QProcessEnvironment>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QHash>
#include <QTimer>
#include "TemporaryImage.h"
#include <QDebug>
#include <QPixmap>
#include <utility>

QString OcrEngine::tesseractPath() {
    QStringList candidates;
    for (const QString &base : ComponentPaths::componentBaseDirectories()) {
        candidates << base + QStringLiteral("/tesseract/tesseract.exe")
                   << base + QStringLiteral("/tesseract.exe")
                   << base + QStringLiteral("/tesseract/tesseract")
                   << base + QStringLiteral("/tesseract");
    }
#ifdef Q_OS_WIN
    candidates << QStringLiteral("C:/Program Files/Tesseract-OCR/tesseract.exe")
               << QStringLiteral("C:/Program Files (x86)/Tesseract-OCR/tesseract.exe");
#endif
    for (const QString &p : candidates) {
        if (QFileInfo(p).isFile()) return p;
    }
    QString envPath = QProcessEnvironment::systemEnvironment().value(QStringLiteral("TESSERACT_PATH"));
    if (!envPath.isEmpty() && QFileInfo::exists(envPath)) return envPath;
    const QString systemTesseract = QStandardPaths::findExecutable(QStringLiteral("tesseract"));
    if (!systemTesseract.isEmpty()) return systemTesseract;
    return QString();
}

static QString findTessdataDir(const QString &exe) {
    if (exe.isEmpty()) return QString();

    const QString environmentPath = QProcessEnvironment::systemEnvironment().value(
        QStringLiteral("TESSDATA_PREFIX"));
    if (!environmentPath.isEmpty()) {
        const QString direct = QDir::cleanPath(environmentPath);
        if (QFileInfo::exists(QDir(direct).filePath(QStringLiteral("eng.traineddata"))))
            return direct;
        const QString nested = QDir(direct).filePath(QStringLiteral("tessdata"));
        if (QFileInfo::exists(QDir(nested).filePath(QStringLiteral("eng.traineddata"))))
            return nested;
    }

    QFileInfo fi(exe);
    QString dir = fi.absoluteDir().absoluteFilePath(QStringLiteral("tessdata"));
    if (QFileInfo::exists(dir)) return dir;
    QStringList fallbacks;
    for (const QString &base : ComponentPaths::componentBaseDirectories()) {
        fallbacks << base + QStringLiteral("/tessdata")
                  << base + QStringLiteral("/tesseract/tessdata");
    }
    for (const QString &p : fallbacks) {
        if (QFileInfo::exists(p)) return p;
    }

    const QString located = QStandardPaths::locate(
        QStandardPaths::GenericDataLocation, QStringLiteral("tessdata"),
        QStandardPaths::LocateDirectory);
    if (!located.isEmpty()) return located;

    const QStringList systemFallbacks = {
        QStringLiteral("/usr/share/tesseract-ocr/5/tessdata"),
        QStringLiteral("/usr/share/tesseract-ocr/4.00/tessdata"),
        QStringLiteral("/usr/local/share/tessdata")
    };
    for (const QString &path : systemFallbacks) {
        if (QFileInfo::exists(path)) return path;
    }
    return QString();
}

QString OcrEngine::tessdataDir()
{
    return findTessdataDir(tesseractPath());
}

QString OcrEngine::mapLanguageTag(const QString &bcp47) {
    static const QHash<QString, QString> kMap = {
        {QStringLiteral("en"),  QStringLiteral("eng")},
        {QStringLiteral("en-US"), QStringLiteral("eng")},
        {QStringLiteral("en-GB"), QStringLiteral("eng")},
        {QStringLiteral("tr"),  QStringLiteral("tur")},
        {QStringLiteral("tr-TR"), QStringLiteral("tur")},
        {QStringLiteral("de"),  QStringLiteral("deu")},
        {QStringLiteral("de-DE"), QStringLiteral("deu")},
        {QStringLiteral("fr"),  QStringLiteral("fra")},
        {QStringLiteral("fr-FR"), QStringLiteral("fra")},
        {QStringLiteral("es"),  QStringLiteral("spa")},
        {QStringLiteral("es-ES"), QStringLiteral("spa")},
        {QStringLiteral("it"),  QStringLiteral("ita")},
        {QStringLiteral("it-IT"), QStringLiteral("ita")},
        {QStringLiteral("ru"),  QStringLiteral("rus")},
        {QStringLiteral("ru-RU"), QStringLiteral("rus")},
        {QStringLiteral("ja"),  QStringLiteral("jpn")},
        {QStringLiteral("ja-JP"), QStringLiteral("jpn")},
        {QStringLiteral("zh"),  QStringLiteral("chi_sim")},
        {QStringLiteral("zh-CN"), QStringLiteral("chi_sim")},
        {QStringLiteral("zh-Hant"), QStringLiteral("chi_tra")},
        {QStringLiteral("zh-TW"), QStringLiteral("chi_tra")},
        {QStringLiteral("ko"),  QStringLiteral("kor")},
        {QStringLiteral("ko-KR"), QStringLiteral("kor")},
        {QStringLiteral("pt"),  QStringLiteral("por")},
        {QStringLiteral("pt-BR"), QStringLiteral("por")},
        {QStringLiteral("pt-PT"), QStringLiteral("por")},
        {QStringLiteral("pl"),  QStringLiteral("pol")},
        {QStringLiteral("pl-PL"), QStringLiteral("pol")},
        {QStringLiteral("nl"),  QStringLiteral("nld")},
        {QStringLiteral("nl-NL"), QStringLiteral("nld")},
    };
    if (bcp47.isEmpty()) return QStringLiteral("eng");
    if (kMap.contains(bcp47)) return kMap.value(bcp47);
    QString lower = bcp47.toLower();
    if (kMap.contains(lower)) return kMap.value(lower);
    QString primary = bcp47.split(QStringLiteral("-")).first().toLower();
    if (kMap.contains(primary)) return kMap.value(primary);
    return bcp47;
}

OcrEngine::OcrEngine(QObject *parent) : QObject(parent) {}

OcrEngine::~OcrEngine()
{
    stopProcess();
}

void OcrEngine::stopProcess()
{
    auto *process = std::exchange(m_proc, nullptr);
    if (!process)
        return;
    process->disconnect(this);
    if (process->state() == QProcess::NotRunning) {
        process->deleteLater();
        return;
    }

    // Keep the file until Tesseract has exited. Destroying a running QProcess
    // here would block the dialog's close event while waiting for the child.
    process->setParent(QCoreApplication::instance());
    connect(process, &QObject::destroyed, [image = m_inputImage]() { Q_UNUSED(image); });
    connect(process, &QProcess::finished, process, &QObject::deleteLater);
    connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            process->deleteLater();
    });
    if (process->state() == QProcess::Starting)
        connect(process, &QProcess::started, process, &QProcess::kill);
    process->kill();
}

void OcrEngine::recognize(const QPixmap &pixmap, const QString &languageTag,
                          const QString &preferredLanguageTag) {
    if (pixmap.isNull()) {
        emit failed(TranslationManager::tr("ocrErrorEmptyImage"));
        return;
    }

    if (m_inputImage) {
        emit failed(TranslationManager::tr("ocrErrorAlreadyRunning"));
        return;
    }

    m_executable = tesseractPath();
    if (m_executable.isEmpty() || !QFileInfo::exists(m_executable)) {
        emit failed(TranslationManager::tr("ocrErrorEngineMissing"));
        return;
    }

    m_inputImage = saveTemporaryImage(pixmap, QStringLiteral("eshot_ocr_XXXXXX.png"), "PNG");
    if (!m_inputImage) {
        emit failed(TranslationManager::tr("ocrErrorTempImage"));
        return;
    }
    m_tessdata = findTessdataDir(m_executable);
    if (languageTag.compare(QStringLiteral("auto"), Qt::CaseInsensitive) == 0)
        startAutomaticRecognition(mapLanguageTag(preferredLanguageTag.trimmed()));
    else
        startPass(mapLanguageTag(languageTag));
}

void OcrEngine::startAutomaticRecognition(const QString &preferredLanguage)
{
    const QStringList installed = installedOcrLanguageCodes(m_tessdata);
    if (installed.isEmpty()) {
        failAndRemoveImage(TranslationManager::tr("ocrErrorNoLanguagePacks"));
        return;
    }

    auto continueWithScript = [this, installed, preferredLanguage](const QString &script) {
        startPass(automaticOcrLanguageArgument(installed, script, preferredLanguage));
    };
    if (ocrScriptDetectionAvailable(m_tessdata))
        startPass(QStringLiteral("osd"), continueWithScript);
    else
        continueWithScript({});
}

void OcrEngine::startPass(const QString &languages,
                          const std::function<void(const QString &)> &scriptDetected)
{
    if (languages.trimmed().isEmpty()) {
        failAndRemoveImage(TranslationManager::tr("ocrErrorNoUsableLanguagePack"));
        return;
    }

    if (!scriptDetected)
        emit languageResolved(languages);
    auto *process = new QProcess(this);
    m_proc = process;
    QStringList args{QDir::toNativeSeparators(m_inputImage->fileName()), QStringLiteral("stdout"),
                     QStringLiteral("-l"), languages, QStringLiteral("--psm"),
                     scriptDetected ? QStringLiteral("0") : QStringLiteral("6")};
    if (!m_tessdata.isEmpty()) {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("TESSDATA_PREFIX"), m_tessdata);
        process->setProcessEnvironment(env);
        args << QStringLiteral("--tessdata-dir") << QDir::toNativeSeparators(m_tessdata);
    }

    // Keep the cold-start allowance separate from recognition time. Detection
    // is optional, so its errors and timeouts fall back to the preferred script.
    auto *deadline = new QTimer(process);
    deadline->setSingleShot(true);
    connect(process, &QProcess::started, deadline, [deadline, detection = bool(scriptDetected)] {
        deadline->start(detection ? 15000 : 120000);
    });
    const auto failPass = [this, process, deadline, scriptDetected](const QString &reason) {
        if (m_proc != process)
            return;
        deadline->stop();
        stopProcess();
        if (scriptDetected)
            scriptDetected({});
        else
            failAndRemoveImage(reason);
    };
    connect(deadline, &QTimer::timeout, this, [failPass] {
        failPass(TranslationManager::tr("ocrErrorTimedOut"));
    });
    connect(process, &QProcess::errorOccurred, this, [process, failPass](QProcess::ProcessError err) {
        // A crashed process also emits finished. FailedToStart does not.
        if (err == QProcess::FailedToStart)
            failPass(TranslationManager::tr("ocrErrorCannotStart") + process->errorString());
    });
    connect(process, &QProcess::finished, this,
            [this, process, deadline, scriptDetected](int exitCode, QProcess::ExitStatus status) {
        if (m_proc != process)
            return;
        deadline->stop();
        const QString outText = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
        const QString errText = QString::fromUtf8(process->readAllStandardError()).trimmed();
        m_proc = nullptr;
        process->deleteLater();
        if (scriptDetected) {
            scriptDetected(ocrScriptFromOsdOutput(outText + QLatin1Char('\n') + errText));
            return;
        }

        m_inputImage.reset();
        if (status != QProcess::NormalExit || exitCode != 0) {
            QString detail = !errText.isEmpty() ? errText : outText;
            if (detail.isEmpty()) detail = QStringLiteral("tesseract exit %1").arg(exitCode);
            qWarning() << "[EShot] OCR tesseract failed:" << detail << "exit=" << exitCode;
            emit failed(QStringLiteral("Tesseract: ") + detail.left(400));
        } else if (outText.isEmpty()) {
            emit failed(TranslationManager::ocrEmpty());
        } else {
            emit textReady(outText);
        }
    });

    deadline->start(10000);
    process->start(m_executable, args);
}

void OcrEngine::failAndRemoveImage(const QString &reason)
{
    m_inputImage.reset();
    emit failed(reason);
}
