#include "core/ImageUploader.h"
#include "ui/UploadDialog.h"

#include <QListWidget>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

// This target links a local uploader instead of the network and credential backends.
namespace {
using Provider = ImageUploader::Provider;
class TestUploader final : public ImageUploader {
public:
    TestUploader(Provider provider, QObject *parent) : ImageUploader(parent), m_provider(provider)
    {
        m_authReadFailed = unavailable;
    }
    Provider provider() const override { return m_provider; }
    QString providerDisplayName() const override { return QStringLiteral("Test"); }
    bool needsAuth() const override { return m_provider == Provider::Catbox; }
    bool authRequired() const override { return false; }
    QString authValue() const override { return credential; }
    bool setAuthValue(const QString &value) override
    {
        ++writes;
        credential = value;
        return true;
    }
    void upload() override { ++uploads; emit uploading(); }
    void cancel() override {}

    static inline bool unavailable = false;
    QString credential;
    int uploads = 0;
    int writes = 0;
private:
    Provider m_provider;
};
}

ImageUploader::ImageUploader(QObject *parent) : QObject(parent) {}
ImageUploader::~ImageUploader() = default;
ImageUploader *ImageUploader::create(Provider provider, QObject *parent)
{
    return new TestUploader(provider, parent);
}
bool ImageUploader::setImage(const QPixmap &pixmap) { return !pixmap.isNull(); }

class UploadDialogTests : public QObject {
    Q_OBJECT
private slots:
    void init()
    {
        if (QGuiApplication::platformName() != QStringLiteral("offscreen"))
            QSKIP("Clipboard checks require an isolated offscreen platform");
        TestUploader::unavailable = false;
    }

    void optionalCredential_data()
    {
        QTest::addColumn<bool>("unavailable");
        QTest::newRow("missing") << false;
        QTest::newRow("read-error") << true;
    }

    void optionalCredential()
    {
        QFETCH(bool, unavailable);
        TestUploader::unavailable = unavailable;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("test.ini"), QSettings::IniFormat);
        UploadDialog dialog(nullptr, &settings, dir.filePath("history.json"));
        auto *uploader = static_cast<TestUploader *>(dialog.m_uploader);
        QPixmap image(8, 8);
        image.fill(Qt::blue);
        dialog.setImage(image);
        dialog.show();
        QCOMPARE(uploader->uploads, unavailable ? 0 : 1);
        QCOMPARE(uploader->writes, 0);
        QVERIFY(!dialog.m_saveAuthBtn->isEnabled());
        if (!unavailable)
            emit uploader->failed("test");
        else
            QVERIFY(!dialog.m_statusLabel->text().isEmpty());

        dialog.m_authEdit->setText("test-value");
        dialog.m_saveAuthBtn->click();
        QCOMPARE(uploader->writes, 1);
        dialog.m_uploadBtn->click();
        QCOMPARE(uploader->writes, 1);
    }

    void onlySuccessChangesProviderAndHistory()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("test.ini"), QSettings::IniFormat);
        settings.setValue("uploadProvider", int(Provider::Uguu));
        UploadDialog dialog(nullptr, &settings, dir.filePath("history.json"));
        QPixmap image(40, 40);
        image.fill(Qt::blue);
        dialog.setImage(image);
        dialog.show();
        auto *previous = dialog.m_uploader;
        emit previous->succeeded("https://example.org/one", "https://example.org/delete");
        QCOMPARE(dialog.m_historyList->count(), 0);
        QVERIFY(dialog.m_copyLinkBtn->isEnabled());
        dialog.m_providerCombo->setCurrentIndex(dialog.m_providerCombo->findData(int(Provider::Catbox)));
        emit previous->succeeded("https://example.org/late", {});
        QVERIFY(dialog.m_linkEdit->text().isEmpty());
        QVERIFY(dialog.m_deleteEdit->text().isEmpty());
        QVERIFY(!dialog.m_copyLinkBtn->isEnabled());
        QVERIFY(!dialog.m_openLinkBtn->isEnabled());
        QCOMPARE(settings.value("uploadProvider").toInt(), int(Provider::Uguu));

        dialog.m_uploadBtn->click();
        emit dialog.m_uploader->failed("test");
        QCOMPARE(settings.value("uploadProvider").toInt(), int(Provider::Uguu));
        dialog.m_uploadBtn->click();
        dialog.m_historyBtn->click();
        QCOMPARE(dialog.m_historyList->count(), 1);
        emit dialog.m_uploader->succeeded("https://example.org/two", {});
        QCOMPARE(settings.value("uploadProvider").toInt(), int(Provider::Catbox));
        QCOMPARE(dialog.m_historyList->count(), 2);
        QVERIFY(!dialog.m_historyList->item(0)->icon().isNull());
    }
};

QTEST_MAIN(UploadDialogTests)
#include "UploadDialogTests.moc"
