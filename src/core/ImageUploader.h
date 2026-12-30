#ifndef IMAGEUPLOADER_H
#define IMAGEUPLOADER_H

#include <QObject>
#include <QString>
#include <QPixmap>
#include <QSharedPointer>
#include <QTemporaryFile>

class QFile;
class QNetworkAccessManager;

class ImageUploader : public QObject {
    Q_OBJECT

public:
    enum class Provider {
        Catbox,
        Uguu,
        Litterbox,
        YandexDisk,
        GoogleDrive,
        TmpFiles,
        TempSh,
        Allwebs,
        RadikalCloud, // service gone, not offered; kept so saved provider numbers stay valid
    };

    struct Result {
        bool ok = false;
        QString url;
        QString deleteUrl;
        QString error;
    };

    explicit ImageUploader(QObject *parent = nullptr);
    ~ImageUploader() override;

    virtual Provider provider() const = 0;
    virtual QString providerDisplayName() const = 0;
    virtual bool needsAuth() const { return false; }
    // False when the credential field is optional and uploads work without it.
    virtual bool authRequired() const { return needsAuth(); }
    bool authReadFailed() const { return m_authReadFailed; }
    virtual QString authValue() const { return QString(); }
    virtual QString authPlaceholder() const { return QString(); }
    // Returns false when the credential could not be stored for later runs.
    virtual bool setAuthValue(const QString &) { return true; }

    bool setImage(const QPixmap &pixmap);
    void setImageFile(const QSharedPointer<QTemporaryFile> &file) { m_image = file; }
    bool hasImage() const;

    virtual void upload() = 0;
    virtual void cancel() = 0;

    static ImageUploader *create(Provider p, QObject *parent = nullptr);

signals:
    void uploading();
    void succeeded(const QString &url, const QString &deleteUrl);
    void failed(const QString &reason);

protected:
    QString loadCredential(const QString &key, QString (*normalize)(const QString &) = nullptr);
    bool m_authReadFailed = false;
    QNetworkAccessManager *nam() const { return m_nam; }
    QString imagePath() const { return m_image ? m_image->fileName() : QString(); }
    QString imageMimeType() const;
    // Unopened QFile for the upload body; use it instead of a plain QFile.
    QFile *newImageFile(QObject *parent) const;

    void finishWithError(const QString &reason);
    void finishWithSuccess(const QString &url, const QString &deleteUrl = QString());

private:
    QNetworkAccessManager *m_nam = nullptr;
    QSharedPointer<QTemporaryFile> m_image;
};

#endif
