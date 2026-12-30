#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>
#include <QVariant>
#include <QLineEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QSlider>
#include <QSettings>
#include <QTabWidget>
#include <QLabel>
#include <QListWidget>
#include <QKeySequenceEdit>
#include <QPushButton>
#include <QMap>
#include <QPointer>
#include <QVector>
#include "../recording/RecordingSettingsPolicy.h"
#include "../core/PlatformHotkey.h"

class QNetworkAccessManager;
class QNetworkReply;
class QGroupBox;
class QFile;
class QProcess;
class QLayout;
class QPainter;

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget *parent = nullptr);
    ~SettingsDialog();

    void setUpdateInfo(bool available, const QString &version, bool busy, const QString &status);
    bool remembersWindowSize() const { return m_rememberSettingsWindowSizeEnabled; }
    void showRecordingTab();
    // Called once at startup: on Linux re-points a stale autostart entry at
    // this copy; on Windows looks up the legacy startup task in the
    // background so opening Settings never waits for schtasks.
    static void refreshAutoStartEntryAtStartup();
    static void prefetchLegacyAutoStartTask();
    // Turns starting at login on or off with the same entry Settings uses
    // (Windows Run key, Linux autostart file); the first-run wizard calls it.
    static bool applyAutoStart(bool enabled);
    static bool isAutoStartEnabled();

signals:
    void updateRequested();

private slots:
    void onBrowse();
    void onSave();
    void onReset();
    void onFilenamePatternChanged(const QString &text);
    void onSelectAllTools();
    void onDeselectAllTools();
    void onHotkeyChanged(const QKeySequence &seq);
    void onDisableWindowsPrintScreenSnipping();
    void onRequestLinuxPrintScreenBinding();
    void onExportSettings();
    void onImportSettings();
    void onThemeChanged();
    void onDownloadEssentialOcr();
    void onDeleteSelectedOcr();
    void onTesseractComponentAction();
    void onFfmpegComponentAction();
#ifdef Q_OS_LINUX
    void onOpenLinuxDependencySetup();
    void onRemoveFromSystem();
#endif

private:
    void done(int result) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void loadSettings();
    void setupUI();
    QWidget* createGeneralTab();
    QWidget* createCaptureTab();
    QWidget* createRecordingTab();
    QWidget* createAppearanceTab();
    QWidget* createInterfaceTab();
    QWidget* createHotkeyTab();
    QWidget* createPackagesTab();

    QString resolvePatternPreview(const QString &pattern) const;
    void syncRecordingQualityPresets();
    void updatePrintScreenConflictUi();
    bool updateHotkeyConflictUi();
    bool packageOperationActive() const;
    void finishPackageOperation();
    void processOcrQueue();
    void refreshPackageStatus();
    void downloadOcrLanguage(const QString &code);
    void deleteOcrLanguage(const QString &code);
    void downloadTesseractComponent();
    void downloadFfmpegComponent();
    void downloadReleaseComponent(const QString &componentDir, const QString &exeName, const QString &statusPrefix);
    void downloadComponentArchive(const QString &url, const QString &assetName, qint64 expectedSize,
                                  const QString &expectedSha256, const QString &componentDir,
                                  const QString &exeName, const QString &statusPrefix);
    void extractComponentArchive(const QString &archivePath, const QString &componentDir,
                                 const QString &exeName, const QString &statusPrefix);
    QString tessdataTargetDir() const;

    // Settings search: one entry per label, check box, form row or group
    // title, built from the widgets when a search starts.
    struct SearchEntry {
        int tab = 0;
        QVector<QPointer<QWidget>> widgets; // highlighted together (a form row)
        QStringList texts;                  // labels and item texts
        QStringList tips;                   // tool tips and placeholders
        QString folded;                     // what the query is matched against
        bool groupTitle = false;
    };
    void buildSearchIndex();
    void indexSearchWidget(QWidget *widget, int tab, int row);
    void indexSearchLayout(QLayout *layout, int tab, int row);
    bool searchEntryShown(const SearchEntry &entry) const;
    QRect searchEntryRect(const SearchEntry &entry, QWidget *host) const;
    void applySearch(const QString &query);
    void stepSearchMatch(int delta);
    void showCurrentSearchMatch();
    void paintSearchMarks(QPainter &painter, int tab, QWidget *host) const;

    QSettings *m_settings = nullptr;
    QTabWidget *m_tabs = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QLabel *m_searchCountLabel = nullptr;
    QVector<SearchEntry> m_searchEntries;
    QStringList m_searchTabTitles;
    QStringList m_searchTabFolded;
    QVector<QWidget *> m_searchOverlays;      // one per tab, over its content
    QWidget *m_searchTabBarOverlay = nullptr; // dims tabs without matches
    QVector<int> m_searchMatches;             // indexes into m_searchEntries
    QVector<bool> m_searchTabDimmed;
    QVector<QVector<QPointer<QWidget>>> m_searchDimmedGroups; // per tab
    int m_currentSearchMatch = -1;
    int m_searchIndexLanguage = -1;
    bool m_searchOpenedVideoAdvanced = false;
    QWidget *m_recordingTab = nullptr;

    // General
    QLineEdit *m_savePathEdit = nullptr;
    QLineEdit *m_screenshotPathEdit = nullptr;
    QLineEdit *m_gifPathEdit = nullptr;
    QLineEdit *m_videoPathEdit = nullptr;
    QLineEdit *m_filenamePatternEdit = nullptr;
    QLabel *m_patternPreviewLabel = nullptr;
    QCheckBox *m_autoStartCheck = nullptr;
    bool m_loadedAutoStart = false;
    QCheckBox *m_runElevatedCheck = nullptr;
    bool m_loadedRunElevated = false;
    QCheckBox *m_showNotificationsCheck = nullptr;
    QWidget *m_notificationOptionsWidget = nullptr;
    QCheckBox *m_notifyCopyCheck = nullptr;
    QCheckBox *m_notifySaveCheck = nullptr;
    QCheckBox *m_notifyGifCheck = nullptr;
    QCheckBox *m_notifyVideoCheck = nullptr;
    QCheckBox *m_notificationOpenFolderCheck = nullptr;
    QCheckBox *m_playSoundCheck = nullptr;
    QCheckBox *m_copyPathAfterSaveCheck = nullptr;
    QGroupBox *m_updateGroup = nullptr;
    QLabel *m_updateStatusLabel = nullptr;
    QPushButton *m_updateButton = nullptr;

    // Packages
    QListWidget *m_packageList = nullptr;
    QLabel *m_packageStatusLabel = nullptr;
    QLabel *m_tesseractStatusLabel = nullptr;
    QLabel *m_ffmpegStatusLabel = nullptr;
    QPushButton *m_tesseractDeleteButton = nullptr;
    QPushButton *m_ffmpegDeleteButton = nullptr;
    QPushButton *m_essentialOcrButton = nullptr;
    QPushButton *m_deleteSelectedOcrButton = nullptr;
    QStringList m_pendingOcrDownloads;
    QString m_activeOcrDownload;
    QString m_packageOperationStatus;
    QNetworkAccessManager *m_packageNetwork = nullptr;
    QNetworkReply *m_packageReply = nullptr;
    QProcess *m_packageExtractProcess = nullptr;
    QFile *m_packageDownloadFile = nullptr;
    QString m_packageDownloadPath;
    qint64 m_packageExpectedSize = 0;

    // Capture
    QComboBox *m_formatCombo = nullptr;
    QSlider *m_qualitySlider = nullptr;
    QSpinBox *m_qualitySpin = nullptr;
    QSpinBox *m_delaySpin = nullptr;
    QCheckBox *m_closeAfterCopyCheck = nullptr;
    QCheckBox *m_instantCopyAfterSelectionCheck = nullptr;
    QCheckBox *m_rememberLastAnnotationToolCheck = nullptr;
    QCheckBox *m_autoLockSelectionCheck = nullptr;

    // Appearance
    QCheckBox *m_darkModeCheck = nullptr;
    QSlider *m_opacitySlider = nullptr;
    QLabel *m_opacityValueLabel = nullptr;
    QComboBox *m_crosshairStyleCombo = nullptr;
    QComboBox *m_trayClickCombo = nullptr;
    QCheckBox *m_captureHintsCheck = nullptr;

    // Accessibility
    QCheckBox *m_highContrastCheck = nullptr;
    QCheckBox *m_blackTrayIconCheck = nullptr;

    // UI - Tool visibility
    QListWidget *m_toolVisibilityList = nullptr;
    QListWidget *m_toolbarControlVisibilityList = nullptr;
    QComboBox *m_visualSearchProviderCombo = nullptr;
    QCheckBox *m_rememberSettingsWindowSizeCheck = nullptr;
    bool m_rememberSettingsWindowSizeEnabled = false;
    // Imported upload provider; it has no widget here, so it is written on Save.
    QVariant m_importedUploadProvider;

    // Shortcut
    QKeySequenceEdit *m_hotkeyEdit = nullptr;
    QKeySequenceEdit *m_recordingPauseHotkeyEdit = nullptr;
    QKeySequenceEdit *m_recordingStopHotkeyEdit = nullptr;
    QKeySequenceEdit *m_recordingCancelHotkeyEdit = nullptr;
    QKeySequenceEdit *m_instantCaptureHotkeyEdit = nullptr;
    QKeySequenceEdit *m_gifCaptureHotkeyEdit = nullptr;
    QKeySequenceEdit *m_videoCaptureHotkeyEdit = nullptr;
    QKeySequenceEdit *m_windowCaptureHotkeyEdit = nullptr;
    QKeySequenceEdit *m_screenCaptureHotkeyEdit = nullptr;
    QKeySequenceEdit *m_lastRegionHotkeyEdit = nullptr;
    QMap<QString, QLabel*> m_overlayConflictLabels;
    QVariantMap m_importedAnnotationStyle;
    QMap<QString, QKeySequenceEdit*> m_overlayHotkeyEdits;
    // Global hotkeys cross-checked for duplicates (HotkeyManager ids).
    struct GlobalHotkeyField {
        int id = 0;
        QKeySequenceEdit *edit = nullptr;
        QString name;
        QLabel *conflictLabel = nullptr;
    };
    QList<GlobalHotkeyField> m_globalHotkeyFields;
    QLabel *m_hotkeyStatusLabel = nullptr;
    QLabel *m_printScreenConflictLabel = nullptr;
    QPushButton *m_printScreenFixButton = nullptr;
    QPushButton *m_linuxPrintScreenBindingButton = nullptr;

    // Recording
    QCheckBox *m_recordingOpenFolderCheck = nullptr;
    QCheckBox *m_recordingCopyToClipboardCheck = nullptr;
    QComboBox *m_gifQualityPresetCombo = nullptr;
    QComboBox *m_videoQualityPresetCombo = nullptr;
    // "Custom" was picked (or stored): edits keep it instead of snapping
    // back to a preset whose values they happen to match.
    // Keep drafts local until Save, including a switch away from Custom.
    std::optional<GifQualityValues> m_customGif;
    std::optional<VideoQualityValues> m_customVideo;
    bool m_gifQualityCustomChosen = false;
    bool m_videoQualityCustomChosen = false;
    QToolButton *m_videoAdvancedToggle = nullptr;
    QWidget *m_videoAdvanced = nullptr;
    QCheckBox *m_videoHardwareEncodingCheck = nullptr;
    QComboBox *m_videoDesktopAudioDeviceCombo = nullptr;
    QSpinBox *m_recordingFpsSpin = nullptr;
    QSpinBox *m_recordingMaxSecSpin = nullptr;
    QComboBox *m_recordingLoopCombo = nullptr;
    QComboBox *m_gifSizePresetCombo = nullptr;
    QSpinBox *m_recordingStartDelaySpin = nullptr;
    QSpinBox *m_videoFpsSpin = nullptr;
    QSpinBox *m_videoMaxSecSpin = nullptr;
    QSpinBox *m_videoCrfSpin = nullptr;
    QCheckBox *m_videoDesktopAudioCheck = nullptr;
    QSlider *m_videoDesktopVolumeSlider = nullptr;
    QSpinBox *m_videoDesktopVolumeSpin = nullptr;
    QCheckBox *m_videoMicrophoneCheck = nullptr;
    QSlider *m_videoMicrophoneVolumeSlider = nullptr;
    QSpinBox *m_videoMicrophoneVolumeSpin = nullptr;
    QComboBox *m_videoMicrophoneDeviceCombo = nullptr;

    // Language
    QComboBox *m_langCombo = nullptr;
};

#endif
