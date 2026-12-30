#ifndef OCRENGINE_H
#define OCRENGINE_H

#include <QObject>
#include <QString>
#include <QPixmap>
#include <QSharedPointer>
#include <functional>

class QTemporaryFile;

class QProcess;

class OcrEngine : public QObject {
    Q_OBJECT

public:
    explicit OcrEngine(QObject *parent = nullptr);
    ~OcrEngine() override;

    void recognize(const QPixmap &pixmap, const QString &languageTag = "auto",
                   const QString &preferredLanguageTag = QString());

    static QString tesseractPath();
    static QString tessdataDir();
    static QString mapLanguageTag(const QString &bcp47);

signals:
    void textReady(const QString &text);
    void failed(const QString &reason);
    void languageResolved(const QString &languageArgument);

private:
    friend class OcrEngineTests;
    void startAutomaticRecognition(const QString &preferredLanguage);
    void startPass(const QString &languages,
                   const std::function<void(const QString &)> &scriptDetected = {});
    void stopProcess();
    void failAndRemoveImage(const QString &reason);

    QString m_executable;
    QString m_tessdata;
    QProcess *m_proc = nullptr;
    QSharedPointer<QTemporaryFile> m_inputImage;
};

#endif
