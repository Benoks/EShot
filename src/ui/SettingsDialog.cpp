#include "MicrophoneSelector.h"
#include "SettingsDialog.h"
#include "../capture/AnnotationPreferences.h"
#include "../core/ComponentPaths.h"
#include "../core/AppLifecyclePolicy.h"
#include "../core/ComponentDownloadPolicy.h"
#include "OnboardingTips.h"
#include "ThemeColors.h"
#include "../core/WindowsElevatedStartup.h"
#include "SettingsHotkeyPolicy.h"
#include "SettingsLayoutPolicy.h"
#include "SettingsSearch.h"
#include "ApplicationTheme.h"
#include "../core/HotkeyManager.h"
#include "../core/WindowCaptureSupport.h"
#include "../core/HotkeySequence.h"
#include "../core/LinuxAutoStartPolicy.h"
#include "../core/LinuxDesktopIntegration.h"
#include "../core/LinuxGnomeShortcutInstaller.h"
#ifdef Q_OS_LINUX
#include "../core/LinuxUninstaller.h"
#endif
#include "../core/OcrEngine.h"
#include "../core/TranslationManager.h"
#include "../recording/AudioDevices.h"
#include "../recording/LinuxRecordingSupport.h"
#include "../recording/RecordingSettingsPolicy.h"
#include "../recording/RecordingDrawerPolicy.h"
#ifdef Q_OS_LINUX
#include "FirstRunWizard.h"
#endif
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSaveFile>
#include <QFileDialog>
#include <QStandardPaths>
#include <QGroupBox>
#include <QFormLayout>
#include <QMessageBox>
#include <QApplication>
#include <QSignalBlocker>
#include <QDir>
#include <QFileInfo>
#include <QDateTime>
#include <QListWidgetItem>
#include <QKeySequenceEdit>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QProcess>
#include <QColor>
#include <QFont>
#include <QAbstractItemView>
#include <QIcon>
#include <QGridLayout>
#include <QScrollArea>
#include <QScreen>
#include <QShowEvent>
#include <QFrame>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSysInfo>
#include <QTimer>
#include <QPointer>
#include <QUrl>
#include <QTabBar>
#include <QStyle>
#include <QToolButton>
#include <QAbstractSpinBox>
#include <QAbstractSlider>
#include <QScrollBar>
#include <QKeyEvent>
#include <QPainter>
#include <QShortcut>
#include <QStyleOptionGroupBox>
#include <QTextDocumentFragment>
#include <algorithm>
#include <functional>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
constexpr UINT defaultWindowCaptureModifiers()
{
#ifdef Q_OS_WIN
    return MOD_SHIFT;
#else
    return 0;
#endif
}

constexpr UINT defaultWindowCaptureVirtualKey()
{
#ifdef Q_OS_WIN
    return VK_SNAPSHOT;
#else
    return 0;
#endif
}

void selectGifMaxSide(QComboBox *combo, int maxSide)
{
    if (maxSide < MinGifMaxSide || maxSide > MaxGifMaxSide)
        maxSide = DefaultGifMaxSide;
    // The recording drawer and imported files also allow non-preset sizes.
    if (combo->findData(maxSide) < 0)
        combo->addItem(QStringLiteral("%1 px").arg(maxSide), maxSide);
    combo->setCurrentIndex(combo->findData(maxSide));
}

QString recordingQualityPresetName(RecordingQualityPreset preset)
{
    switch (preset) {
    case RecordingQualityPreset::Small:
        return TranslationManager::tr("recQualitySmall");
    case RecordingQualityPreset::Balanced:
        return TranslationManager::tr("recQualityBalanced");
    case RecordingQualityPreset::High:
        return TranslationManager::tr("recQualityHigh");
    case RecordingQualityPreset::Custom:
        break;
    }
    return TranslationManager::tr("recQualityCustom");
}

SettingsHotkeyDefinition storedRecordingHotkey(const QSettings &settings, RecordingHotkeyAction action)
{
    const SettingsHotkeyDefinition fallback = platformDefaultRecordingHotkey(action);
    return {static_cast<quint32>(settings.value(recordingHotkeyModifiersKey(action), fallback.modifiers).toUInt()),
            static_cast<quint32>(settings.value(recordingHotkeyVirtualKeyKey(action), fallback.virtualKey).toUInt())};
}

// A form label such as "Video:" without its trailing colon, for messages.
QString labelName(QString label)
{
    while (!label.isEmpty() && (label.endsWith(QLatin1Char(':')) || label.endsWith(QChar(0xFF1A))
                                || label.endsWith(QLatin1Char(' '))))
        label.chop(1);
    return label;
}

QStringList defaultAnnotationTools()
{
    return {"Pen","Arrow","Line","Rectangle","Circle","Text","Highlighter","SemiRect","Blur","Pixelate","Counter","Eraser"};
}

QStringList defaultToolbarControls()
{
    return {"Color","Eyedropper","Lock","Undo","Redo","Ocr","Upload","GoogleLens","Video"};
}

struct OverlayShortcutDef {
    QString key;
    QString label;
    QString defaultSequence;
};

QVector<OverlayShortcutDef> overlayShortcutDefaults()
{
    return {
        {"toolPen", TranslationManager::toolPen(), "P"},
        {"toolArrow", TranslationManager::toolArrow(), "A"},
        {"toolLine", TranslationManager::toolLine(), "L"},
        {"toolRectangle", TranslationManager::toolRect(), "R"},
        {"toolCircle", TranslationManager::toolCircle(), "C"},
        {"toolText", TranslationManager::toolText(), "T"},
        {"toolHighlighter", TranslationManager::toolHighlighter(), "H"},
        {"toolSemiRect", TranslationManager::toolSemiRect(), "D"},
        {"toolBlur", TranslationManager::toolBlur(), "B"},
        {"toolPixelate", TranslationManager::toolPixelate(), "M"},
        {"toolCounter", TranslationManager::toolCounter(), "N"},
        {"toolEraser", TranslationManager::toolEraser(), "X"},
        {"actionEyedropper", TranslationManager::toolEyedropper(), "I"},
        {"actionLock", TranslationManager::actionLock(), "K"},
        {"actionUndo", TranslationManager::toolUndo(), "Ctrl+Z"},
        {"actionRedo", TranslationManager::toolRedo(), "Ctrl+Shift+Z"},
        {"actionDuplicate", TranslationManager::tr("actionDuplicate"), "Ctrl+D"},
        {"actionCopy", TranslationManager::actionCopy(), "Ctrl+C"},
        {"actionSave", TranslationManager::actionSave(), "Ctrl+S"},
        {"actionSaveAs", TranslationManager::pinnedSave(), "Ctrl+Shift+S"},
        {"actionPin", TranslationManager::actionPin(), "Ctrl+P"},
        {"actionOcr", TranslationManager::actionOcr(), "Ctrl+O"},
        {"actionUpload", TranslationManager::uploadToService(), "Ctrl+U"},
        {"actionGoogleLens", TranslationManager::visualSearchAction(), "Ctrl+L"},
        {"actionGif", TranslationManager::recordingStartTitle(), "Ctrl+G"},
        {"actionVideo", TranslationManager::videoRecordingTitle(), "Ctrl+Shift+V"}
    };
}

QString cleanToolLabel(const QString &label)
{
    int space = label.indexOf(' ');
    if (space > 0 && !label.at(0).isLetterOrNumber())
        return label.mid(space + 1);
    return label;
}


// Paints search highlights over a widget without changing its layout; mouse
// events pass through to the controls underneath.
class SearchOverlay : public QWidget
{
public:
    SearchOverlay(QWidget *host, std::function<void(QPainter &, QWidget *)> paint)
        : QWidget(host), m_paint(std::move(paint))
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
        host->installEventFilter(this);
        setGeometry(host->rect());
        hide();
    }

    // Repaints when a highlighted widget moves, resizes or is shown/hidden.
    void watch(QWidget *widget)
    {
        if (widget && !m_watched.contains(widget)) {
            m_watched.append(widget);
            widget->installEventFilter(this);
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Resize:
            if (watched == parentWidget())
                setGeometry(parentWidget()->rect());
            Q_FALLTHROUGH();
        case QEvent::Move:
        case QEvent::Show:
        case QEvent::Hide:
        case QEvent::LayoutRequest:
            if (isVisible())
                update();
            break;
        default:
            break;
        }
        return false;
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        m_paint(painter, parentWidget());
    }

private:
    std::function<void(QPainter &, QWidget *)> m_paint;
    QList<QPointer<QWidget>> m_watched;
};

// Text of a label without markup.
QString plainLabelText(const QLabel *label)
{
    const QString text = label->text();
    return Qt::mightBeRichText(text) ? QTextDocumentFragment::fromHtml(text).toPlainText() : text;
}

// Input widgets have no text of their own; a label in front of one names it.
bool isSearchField(const QWidget *widget)
{
    return qobject_cast<const QLineEdit *>(widget) || qobject_cast<const QAbstractSpinBox *>(widget)
        || qobject_cast<const QComboBox *>(widget) || qobject_cast<const QAbstractSlider *>(widget)
        || qobject_cast<const QKeySequenceEdit *>(widget) || qobject_cast<const QAbstractItemView *>(widget);
}

}

SettingsDialog::SettingsDialog(QWidget *parent) : QDialog(parent)
{
    // Strip maximize button to prevent Windows 11 ARM64 Snap Layouts crash when dragging near top edge
    setWindowFlags(windowFlags() & ~Qt::WindowMaximizeButtonHint);
    setWindowTitle(TranslationManager::settingsTitle());
    setWindowIcon(QIcon(":/icons/pen.svg"));
    setMinimumSize(560, 400); // Small enough to fit on 150% scaled 768p screens
    setMaximumSize(750, 800);

    m_settings = new QSettings("EShot", "EShot", this);
    m_packageNetwork = new QNetworkAccessManager(this);
    setupUI();
    loadSettings();
}

SettingsDialog::~SettingsDialog()
{
    // abort() emits finished() right away; its handlers would show an
    // "Operation canceled" error on this half-destroyed dialog.
    if (m_packageReply) {
        m_packageReply->disconnect(this);
        m_packageReply->abort();
    }
    // Killing the installer between removing the old component and copying
    // the new one would leave FFmpeg/Tesseract missing. Let it finish.
    if (m_packageExtractProcess && m_packageExtractProcess->state() != QProcess::NotRunning) {
        QProcess *process = m_packageExtractProcess;
        m_packageExtractProcess = nullptr;
        process->disconnect(this);
        process->setParent(nullptr);
        connect(process, &QProcess::finished, process, &QObject::deleteLater);
    }
    if (m_packageDownloadFile) {
        m_packageDownloadFile->close();
        delete m_packageDownloadFile;
    }
}

void SettingsDialog::setUpdateInfo(bool available, const QString &version, bool busy, const QString &status)
{
    if (m_updateStatusLabel) {
        QString text = status;
        if (text.isEmpty())
            text = available
                ? TranslationManager::updateStatusAvailable(version)
                : TranslationManager::updateStatusIdle();
        m_updateStatusLabel->setText(text);
    }
    if (m_updateGroup)
        m_updateGroup->setVisible(available || busy);
    if (m_updateButton) {
        m_updateButton->setEnabled(!busy);
        m_updateButton->setText(available ? TranslationManager::updateNow() : TranslationManager::checkForUpdates());
        ThemeColors::setStyleSheet(m_updateButton, available
            ? QStringLiteral("color: @caution; font-weight: 600;")
            : QString());
    }
}

struct OcrPackageDef {
    const char *code;
    const char *name;
    bool recommended;
    bool essential;
};

QVector<OcrPackageDef> ocrPackageDefs()
{
    return {
        {"eng", "English", true, true},
        {"tur", "Turkish", true, true},
        {"rus", "Russian", true, false},
        {"deu", "German", false, false},
        {"fra", "French", false, false},
        {"spa", "Spanish", false, false},
        {"ita", "Italian", false, false},
        {"por", "Portuguese", false, false},
        {"pol", "Polish", false, false},
        {"nld", "Dutch", false, false},
        {"jpn", "Japanese", false, false},
        {"kor", "Korean", false, false},
        {"chi_sim", "Chinese Simplified", false, false},
    };
}

QString packageStatusText(bool installed)
{
    return installed
        ? TranslationManager::tr("packageInstalled")
        : TranslationManager::tr("packageMissingDownloadable");
}

QString packageSourceUrl(const QString &code)
{
    return tessdataDownloadUrl(code);
}

// Bundled or downloaded component folder that contains the executable.
QString bundledComponentDir(const QString &component)
{
    const QString dir = ComponentPaths::installedComponentDirectory(component);
    if (dir.isEmpty())
        return {};
    for (const QString &name : {component + QStringLiteral(".exe"), component}) {
        if (QFileInfo(QDir(dir).filePath(name)).isFile())
            return dir;
    }
    return {};
}

QString bundledTesseractDir()
{
    return bundledComponentDir(QStringLiteral("tesseract"));
}

QString bundledFfmpegDir()
{
    return bundledComponentDir(QStringLiteral("ffmpeg"));
}

QString componentExeName(const QString &base)
{
#ifdef Q_OS_WIN
    return base + QStringLiteral(".exe");
#else
    return base;
#endif
}

QString psQuote(QString value)
{
    value.replace(QStringLiteral("'"), QStringLiteral("''"));
    return QStringLiteral("'") + value + QStringLiteral("'");
}

QString SettingsDialog::resolvePatternPreview(const QString &pattern) const
{
    QDateTime now = QDateTime::currentDateTime();
    QString r = pattern;
    r.replace("%Y", now.toString("yyyy"));
    r.replace("%y", now.toString("yy"));
    r.replace("%M", now.toString("MM"));
    r.replace("%D", now.toString("dd"));
    r.replace("%h", now.toString("HH"));
    r.replace("%m", now.toString("mm"));
    r.replace("%s", now.toString("ss"));
    r.replace("%T", "WindowTitle");
    return r;
}

#ifdef Q_OS_WIN
namespace {
constexpr const wchar_t *StartupApprovedKey =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";

// Versions before 4.4.0 started EShot through an elevated scheduled task.
// schtasks takes up to seconds, so it runs once in the background and the
// result is cached: -1 unknown, 0 absent, 1 present.
int s_legacyAutoStartTask = -1;
QPointer<QProcess> s_legacyAutoStartQuery;

bool legacyAutoStartTaskExists()
{
    QProcess query;
    query.start(QStringLiteral("schtasks"),
                {QStringLiteral("/Query"), QStringLiteral("/TN"), QStringLiteral("EShot")});
    const bool exists = query.waitForFinished(3000) && query.exitStatus() == QProcess::NormalExit
        && query.exitCode() == 0;
    s_legacyAutoStartTask = exists ? 1 : 0;
    return exists;
}

bool startupApprovedDisabled()
{
    BYTE data[64] = {};
    DWORD size = sizeof(data);
    const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, StartupApprovedKey, L"EShot",
                                        RRF_RT_REG_BINARY, nullptr, data, &size);
    if (status != ERROR_SUCCESS)
        return false;
    return AppLifecyclePolicy::windowsStartupApprovedDisabled(
        QByteArray(reinterpret_cast<const char *>(data), int(size)));
}

// Turning autostart on in EShot also undoes "Disable" in Task Manager.
void clearStartupApprovedDisabled()
{
    RegDeleteKeyValueW(HKEY_CURRENT_USER, StartupApprovedKey, L"EShot");
}
}

void SettingsDialog::prefetchLegacyAutoStartTask()
{
    if (s_legacyAutoStartTask >= 0 || s_legacyAutoStartQuery)
        return;
    auto *query = new QProcess(qApp);
    s_legacyAutoStartQuery = query;
    QObject::connect(query, &QProcess::finished, query,
                     [query](int exitCode, QProcess::ExitStatus status) {
        s_legacyAutoStartTask = status == QProcess::NormalExit && exitCode == 0 ? 1 : 0;
        query->deleteLater();
    });
    QObject::connect(query, &QProcess::errorOccurred, query, [query](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        s_legacyAutoStartTask = 0;
        query->deleteLater();
    });
    query->start(QStringLiteral("schtasks"),
                 {QStringLiteral("/Query"), QStringLiteral("/TN"), QStringLiteral("EShot")});
}
#else
void SettingsDialog::prefetchLegacyAutoStartTask() {}
#endif

#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
static QString linuxAutoStartEntryPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation))
        .filePath(QStringLiteral("autostart/io.github.benoks.EShot.desktop"));
}

static QString linuxAutoStartEntryText()
{
    QFile file(linuxAutoStartEntryPath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(file.readAll());
}

static QString linuxCurrentAutoStartExecutable()
{
    return LinuxAutoStartPolicy::executablePath(
        qEnvironmentVariable("APPIMAGE"), QCoreApplication::applicationFilePath());
}
#endif

bool SettingsDialog::isAutoStartEnabled()
{
#ifdef Q_OS_WIN
    // Startup is per-user; an old scheduled task may belong to another account.
    QSettings runKey(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                     QSettings::NativeFormat);
    const QString runEntry = runKey.value(QStringLiteral("EShot")).toString();
    QString appPath = QCoreApplication::applicationFilePath().replace('/', '\\');
    if (runEntry.compare(QStringLiteral("\"%1\" --silent").arg(appPath), Qt::CaseInsensitive) == 0)
        return !startupApprovedDisabled();
    // Show a leftover legacy task as enabled so it can be switched off here.
    // Never wait for schtasks while Settings opens; see legacyAutoStartResolved.
    return s_legacyAutoStartTask == 1;
#else
    // A working login entry may belong to an installed copy while a
    // temporary build is running. Only an explicit change should replace it.
    return LinuxAutoStartPolicy::entryEnabled(linuxAutoStartEntryText());
#endif
}

// The first-run wizard can explicitly select this copy for login startup.
static bool autoStartEntryTargetsOtherCopy()
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    const QString text = linuxAutoStartEntryText();
    return LinuxAutoStartPolicy::entryEnabled(text)
        && LinuxAutoStartPolicy::entryExecutable(text) != linuxCurrentAutoStartExecutable();
#else
    return false;
#endif
}

static bool setAutoStartEnabled(bool enabled)
{
#ifdef Q_OS_WIN
    // Remove the old elevated task. It may belong to a different administrator
    // account on corporate machines, in which case deleting it fails. Skip
    // schtasks entirely once it is known that there is no such task.
    if (s_legacyAutoStartTask != 0) {
        QProcess::execute(QStringLiteral("schtasks"),
                          {QStringLiteral("/Delete"), QStringLiteral("/TN"), QStringLiteral("EShot"), QStringLiteral("/F")});
        if (legacyAutoStartTaskExists() && !enabled)
            return false;
    }
    if (enabled)
        clearStartupApprovedDisabled();

    QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                  QSettings::NativeFormat);
    if (enabled) {
        const QString appPath = QCoreApplication::applicationFilePath().replace('/', '\\');
        reg.setValue(QStringLiteral("EShot"), QStringLiteral("\"%1\" --silent").arg(appPath));
    } else {
        reg.remove(QStringLiteral("EShot"));
    }
    reg.sync();
    return reg.status() == QSettings::NoError;
#else
    const QString autostartDir = QDir(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation))
        .filePath(QStringLiteral("autostart"));
    const QString desktopPath = QDir(autostartDir).filePath(QStringLiteral("io.github.benoks.EShot.desktop"));
    if (!enabled)
        return !QFileInfo::exists(desktopPath) || QFile::remove(desktopPath);

    QDir dir(autostartDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral(".")))
        return false;

    const QString appPath = LinuxAutoStartPolicy::executablePath(
        qEnvironmentVariable("APPIMAGE"), QCoreApplication::applicationFilePath());
    const QString sessionType = qEnvironmentVariable("XDG_SESSION_TYPE");
    const QString desktopName = qEnvironmentVariable("XDG_CURRENT_DESKTOP",
                                                       qEnvironmentVariable("XDG_SESSION_DESKTOP"));
    const QString execLine = LinuxAutoStartPolicy::commandLine(
        appPath, desktopName, QString(), sessionType,
        qEnvironmentVariable("ESHOT_CAPTURE_BACKEND"));
    const QString desktop = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=EShot\n"
        "Comment=Start EShot in the background\n"
        "Exec=%1\n"
        "Icon=io.github.benoks.EShot-v4\n"
        "Terminal=false\n"
        "StartupNotify=false\n"
        "X-KDE-StartupNotify=false\n"
        "X-GNOME-Autostart-enabled=true\n")
        .arg(execLine);

    QFile file(desktopPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    file.write(desktop.toUtf8());
    file.close();
    return file.error() == QFile::NoError;
#endif
}

static QString printScreenConflictTitle()
{
    return TranslationManager::printScreenConflictTitle();
}

static QString printScreenConflictMessage()
{
    return TranslationManager::printScreenConflictMessage();
}

static QString printScreenConflictFixText()
{
    return TranslationManager::printScreenConflictFix();
}

void SettingsDialog::setupUI()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(12);

    QLabel *titleLabel = new QLabel(TranslationManager::settingsTitle());
    QFont tf = titleLabel->font(); tf.setPointSize(16); tf.setBold(true);
    titleLabel->setFont(tf);
    QHBoxLayout *titleRow = new QHBoxLayout();
    titleRow->addWidget(titleLabel);
    titleRow->addStretch();

    m_searchCountLabel = new QLabel(this);
    ThemeColors::setStyleSheet(m_searchCountLabel, "color: @muted; font-size: 12px;");
    titleRow->addWidget(m_searchCountLabel);
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(TranslationManager::tr("settingsSearchPlaceholder"));
    m_searchEdit->setAccessibleName(m_searchEdit->placeholderText());
    m_searchEdit->setToolTip(TranslationManager::tr("settingsSearchTip"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setMinimumWidth(220);
    m_searchEdit->installEventFilter(this);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &SettingsDialog::applySearch);
    titleRow->addWidget(m_searchEdit);
    mainLayout->addLayout(titleRow);

    auto *findShortcut = new QShortcut(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, this, [this]() {
        m_searchEdit->setFocus(Qt::ShortcutFocusReason);
        m_searchEdit->selectAll();
    });

    QTabWidget *tabs = new QTabWidget(this);
    m_tabs = tabs;
    tabs->addTab(createGeneralTab(),     TranslationManager::tabGeneral());
    tabs->addTab(createPackagesTab(),    TranslationManager::tr("tabPackages"));
    tabs->addTab(createCaptureTab(),     TranslationManager::tabCapture());
    m_recordingTab = createRecordingTab();
    tabs->addTab(m_recordingTab,         TranslationManager::tabRecording());
    tabs->addTab(createAppearanceTab(),  TranslationManager::tabAppearance());
    tabs->addTab(createInterfaceTab(),   TranslationManager::tabInterface());
    tabs->addTab(createHotkeyTab(),      TranslationManager::tabHotkey());
    mainLayout->addWidget(tabs);

    // Search marks: one overlay per tab content and one over the tab bar.
    for (int tab = 0; tab < tabs->count(); ++tab) {
        QWidget *page = tabs->widget(tab);
        auto *scroll = page->findChild<QScrollArea *>();
        QWidget *host = scroll && scroll->widget() ? scroll->widget() : page;
        m_searchOverlays.append(new SearchOverlay(host, [this, tab](QPainter &painter, QWidget *content) {
            paintSearchMarks(painter, tab, content);
        }));
    }
    m_searchTabBarOverlay = new SearchOverlay(tabs->tabBar(), [this](QPainter &painter, QWidget *tabBar) {
        auto *bar = static_cast<QTabBar *>(tabBar);
        QColor shade = bar->palette().color(QPalette::Window);
        shade.setAlpha(150);
        for (int tab = 0; tab < bar->count() && tab < m_searchTabDimmed.size(); ++tab) {
            if (m_searchTabDimmed[tab])
                painter.fillRect(bar->tabRect(tab), shade);
        }
    });
    connect(tabs, &QTabWidget::currentChanged, this, [this](int tab) {
        // Picking a tab by hand while searching jumps to its first match.
        if (m_searchMatches.isEmpty())
            return;
        if (m_currentSearchMatch >= 0 && m_searchEntries[m_searchMatches[m_currentSearchMatch]].tab == tab)
            return;
        for (int i = 0; i < m_searchMatches.size(); ++i) {
            if (m_searchEntries[m_searchMatches[i]].tab == tab) {
                m_currentSearchMatch = i;
                showCurrentSearchMatch();
                return;
            }
        }
    });

    const QMargins margins = mainLayout->contentsMargins();
    const int frameWidth = tabs->style()->pixelMetric(QStyle::PM_DefaultFrameWidth, nullptr, tabs) * 2;
    const int horizontalChrome = margins.left() + margins.right() + frameWidth + 4;
    const int fittedWidth = settingsDialogWidthForTabs(
        tabs->tabBar()->sizeHint().width(), horizontalChrome, 560);
    setMinimumWidth(fittedWidth);
    setMaximumWidth(qMax(750, fittedWidth));

    QHBoxLayout *btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    QPushButton *resetBtn = new QPushButton(TranslationManager::reset(), this);
    ThemeColors::setStyleSheet(resetBtn, "color: @danger;");
    connect(resetBtn, &QPushButton::clicked, this, &SettingsDialog::onReset);
    btnLayout->addWidget(resetBtn);

    QPushButton *cancelBtn = new QPushButton(TranslationManager::cancel(), this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(cancelBtn);

    QPushButton *saveBtn = new QPushButton(TranslationManager::save(), this);
    saveBtn->setDefault(true);
    // The dark theme styles the default button itself (eshotDialogStyleSheet).
    if (ThemeColors::currentTheme() != ThemeColors::Theme::Dark) {
        saveBtn->setStyleSheet(R"(
            QPushButton { background-color: #0078D4; color: white; border: none;
                          padding: 8px 24px; border-radius: 4px; font-weight: bold; }
            QPushButton:hover { background-color: #1a8cff; }
        )");
    }
    connect(saveBtn, &QPushButton::clicked, this, &SettingsDialog::onSave);

    // Sizes only after the dialog style sheet applies to the buttons.
    for (QPushButton *button : {resetBtn, cancelBtn, saveBtn})
        button->ensurePolished();
    const QSize actionButtonSize = settingsDialogActionButtonSize(
        {resetBtn->sizeHint(), cancelBtn->sizeHint(), saveBtn->sizeHint()});
    resetBtn->setFixedSize(actionButtonSize);
    cancelBtn->setFixedSize(actionButtonSize);
    saveBtn->setFixedSize(actionButtonSize);
    btnLayout->addWidget(saveBtn);

    mainLayout->addLayout(btnLayout);
}

QWidget* SettingsDialog::createGeneralTab()
{
    QWidget *tab = new QWidget();
    QVBoxLayout *outerLayout = new QVBoxLayout(tab);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    QScrollArea *scroll = new QScrollArea(tab);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QWidget *content = new QWidget(scroll);
    QVBoxLayout *layout = new QVBoxLayout(content);

    m_updateGroup = new QGroupBox(TranslationManager::updateTitle());
    QVBoxLayout *updateLayout = new QVBoxLayout(m_updateGroup);
    m_updateStatusLabel = new QLabel(TranslationManager::updateStatusIdle(), m_updateGroup);
    m_updateStatusLabel->setWordWrap(true);
    ThemeColors::setStyleSheet(m_updateStatusLabel, "color: @muted; font-size: 12px;");
    m_updateButton = new QPushButton(TranslationManager::updateNow(), m_updateGroup);
    connect(m_updateButton, &QPushButton::clicked, this, &SettingsDialog::updateRequested);
    updateLayout->addWidget(m_updateStatusLabel);
    updateLayout->addWidget(m_updateButton);
    m_updateGroup->setVisible(false);
    layout->addWidget(m_updateGroup);

    // Language selection
    QGroupBox *langGroup = new QGroupBox(TranslationManager::language());
    QHBoxLayout *langLayout = new QHBoxLayout(langGroup);
    m_langCombo = new QComboBox();
    m_langCombo->addItem(TranslationManager::langTurkish(), "tr");
    m_langCombo->addItem(TranslationManager::langEnglish(), "en");
    m_langCombo->addItem(TranslationManager::langGerman(), "de");
    m_langCombo->addItem(TranslationManager::langFrench(), "fr");
    m_langCombo->addItem(TranslationManager::langSpanish(), "es");
    m_langCombo->addItem(TranslationManager::langJapanese(), "ja");
    m_langCombo->addItem(TranslationManager::langChinese(), "zh");
    m_langCombo->addItem(TranslationManager::langRussian(), "ru");
    m_langCombo->setToolTip(TranslationManager::tipLanguage());
    langLayout->addWidget(m_langCombo);
    langLayout->addStretch();
    layout->addWidget(langGroup);

    // Save directory
    QGroupBox *pathGroup = new QGroupBox(TranslationManager::saveDir());
    QHBoxLayout *pathLayout = new QHBoxLayout(pathGroup);
    m_savePathEdit = new QLineEdit();
    m_savePathEdit->setPlaceholderText(TranslationManager::saveDirDesc());
    m_savePathEdit->setToolTip(TranslationManager::tipSaveDir());
    QPushButton *browseBtn = new QPushButton(TranslationManager::browse());
    connect(browseBtn, &QPushButton::clicked, this, &SettingsDialog::onBrowse);
    pathLayout->addWidget(m_savePathEdit);
    pathLayout->addWidget(browseBtn);
    layout->addWidget(pathGroup);

    QGroupBox *mediaPathGroup = new QGroupBox(TranslationManager::tr("mediaFolders"));
    QFormLayout *mediaPathLayout = new QFormLayout(mediaPathGroup);
    auto makePathRow = [this, mediaPathGroup](QLineEdit **editPtr, const QString &placeholder) {
        QWidget *row = new QWidget(mediaPathGroup);
        QHBoxLayout *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(6);
        *editPtr = new QLineEdit(row);
        (*editPtr)->setPlaceholderText(placeholder);
        QPushButton *browse = new QPushButton(TranslationManager::browse(), row);
        browse->setFixedWidth(82);
        connect(browse, &QPushButton::clicked, this, [this, editPtr]() {
            QString start = (*editPtr)->text().trimmed();
            if (start.isEmpty() && m_savePathEdit)
                start = m_savePathEdit->text().trimmed();
            QString dir = QFileDialog::getExistingDirectory(this, TranslationManager::saveDir(), start);
            if (!dir.isEmpty())
                (*editPtr)->setText(dir);
        });
        rowLayout->addWidget(*editPtr);
        rowLayout->addWidget(browse);
        return row;
    };
    mediaPathLayout->addRow(TranslationManager::tr("screenshotsLabel"),
                            makePathRow(&m_screenshotPathEdit, TranslationManager::tr("defaultFolderHint")));
    mediaPathLayout->addRow(QStringLiteral("GIF:"),
                            makePathRow(&m_gifPathEdit, TranslationManager::tr("defaultFolderHint")));
    mediaPathLayout->addRow(TranslationManager::tr("videosLabel"),
                            makePathRow(&m_videoPathEdit, TranslationManager::tr("defaultFolderHint")));
    layout->addWidget(mediaPathGroup);

    // Filename template
    QGroupBox *fnGroup = new QGroupBox(TranslationManager::filenamePattern());
    QVBoxLayout *fnLayout = new QVBoxLayout(fnGroup);
    m_filenamePatternEdit = new QLineEdit();
    m_filenamePatternEdit->setPlaceholderText("Screenshot_%Y-%M-%D_%h-%m-%s");
    m_filenamePatternEdit->setToolTip(TranslationManager::tr("tipFilenamePattern"));
    connect(m_filenamePatternEdit, &QLineEdit::textChanged, this, &SettingsDialog::onFilenamePatternChanged);
    fnLayout->addWidget(m_filenamePatternEdit);
    m_patternPreviewLabel = new QLabel();
    ThemeColors::setStyleSheet(m_patternPreviewLabel, "color: @hint; font-style: italic;");
    fnLayout->addWidget(m_patternPreviewLabel);
    QLabel *helpLabel = new QLabel(TranslationManager::patternVars());
    helpLabel->setWordWrap(true);
    ThemeColors::setStyleSheet(helpLabel, "color: @hint; font-size: 12px;");
    fnLayout->addWidget(helpLabel);
    layout->addWidget(fnGroup);

    // General options
    QGroupBox *genGroup = new QGroupBox(TranslationManager::generalOptions());
    QVBoxLayout *genLayout = new QVBoxLayout(genGroup);
    m_autoStartCheck         = new QCheckBox(TranslationManager::autoStart());
    m_showNotificationsCheck = new QCheckBox(TranslationManager::showNotifications());
    m_playSoundCheck         = new QCheckBox(TranslationManager::playSound());
    m_copyPathAfterSaveCheck = new QCheckBox(TranslationManager::copyPathAfterSave());
    m_autoStartCheck->setToolTip(TranslationManager::tipAutoStart());
    m_showNotificationsCheck->setToolTip(TranslationManager::tipNotifications());
    m_playSoundCheck->setToolTip(TranslationManager::tipPlaySound());
    m_copyPathAfterSaveCheck->setToolTip(TranslationManager::tipCopyPath());
    genLayout->addWidget(m_autoStartCheck);
    if (WindowsElevatedStartup::isSupported()) {
        // Opt-in: running as the signed-in user is the default since 4.4.0.
        m_runElevatedCheck = new QCheckBox(TranslationManager::tr("runElevated"));
        m_runElevatedCheck->setToolTip(TranslationManager::tr("runElevatedTip"));
        genLayout->addWidget(m_runElevatedCheck);
        auto *runElevatedNote = new QLabel(TranslationManager::tr("runElevatedNote"));
        runElevatedNote->setWordWrap(true);
        runElevatedNote->setStyleSheet(QStringLiteral("color: #888; font-size: 11px; margin-left: 22px;"));
        genLayout->addWidget(runElevatedNote);
        // A per-user or portable copy lives in a folder any program the user
        // runs can write to; starting it elevated without a prompt would hand
        // those programs admin rights. Say so plainly (confirmed again on save).
        if (!WindowsElevatedStartup::currentInstallIsAdminProtected()) {
            auto *unsafeNote = new QLabel(TranslationManager::runElevatedUnsafeInstall());
            unsafeNote->setWordWrap(true);
            unsafeNote->setStyleSheet(QStringLiteral("color: #e0a030; font-size: 11px; margin-left: 22px;"));
            genLayout->addWidget(unsafeNote);
        }
    }
    genLayout->addWidget(m_showNotificationsCheck);
    m_notificationOptionsWidget = new QWidget(genGroup);
    QVBoxLayout *notifLayout = new QVBoxLayout(m_notificationOptionsWidget);
    notifLayout->setContentsMargins(22, 0, 0, 0);
    notifLayout->setSpacing(2);
    m_notifyCopyCheck = new QCheckBox(TranslationManager::notifyCopy(), m_notificationOptionsWidget);
    m_notifySaveCheck = new QCheckBox(TranslationManager::notifySave(), m_notificationOptionsWidget);
    m_notifyGifCheck = new QCheckBox(TranslationManager::notifyGif(), m_notificationOptionsWidget);
    m_notifyVideoCheck = new QCheckBox(TranslationManager::notifyVideo(), m_notificationOptionsWidget);
    m_notificationOpenFolderCheck = new QCheckBox(
        TranslationManager::notificationOpenFolder(), m_notificationOptionsWidget);
    m_notifyCopyCheck->setToolTip(TranslationManager::tr("tipNotifyCopy"));
    m_notifySaveCheck->setToolTip(TranslationManager::tr("tipNotifySave"));
    m_notifyGifCheck->setToolTip(TranslationManager::tr("tipNotifyGif"));
    m_notifyVideoCheck->setToolTip(TranslationManager::tr("tipNotifyVideo"));
    m_notificationOpenFolderCheck->setToolTip(TranslationManager::tr("tipNotificationOpenFolder"));
    notifLayout->addWidget(m_notifyCopyCheck);
    notifLayout->addWidget(m_notifySaveCheck);
    notifLayout->addWidget(m_notifyGifCheck);
    notifLayout->addWidget(m_notifyVideoCheck);
    notifLayout->addWidget(m_notificationOpenFolderCheck);
    auto updateNotifChildren = [this](bool enabled) {
        if (m_notificationOptionsWidget) m_notificationOptionsWidget->setEnabled(enabled);
    };
    connect(m_showNotificationsCheck, &QCheckBox::toggled, this, updateNotifChildren);
    genLayout->addWidget(m_notificationOptionsWidget);
    genLayout->addWidget(m_playSoundCheck);
    genLayout->addWidget(m_copyPathAfterSaveCheck);
    layout->addWidget(genGroup);

    // Accessibility
    QGroupBox *accessGroup = new QGroupBox(TranslationManager::accessibility());
    QVBoxLayout *accessLayout = new QVBoxLayout(accessGroup);
    m_highContrastCheck = new QCheckBox(TranslationManager::highContrast());
    m_blackTrayIconCheck = new QCheckBox(TranslationManager::trayIconDark());
    m_highContrastCheck->setToolTip(TranslationManager::tipHighContrast());
    m_blackTrayIconCheck->setToolTip(TranslationManager::tipTrayIcon());
    connect(m_highContrastCheck, &QCheckBox::toggled, this, &SettingsDialog::onThemeChanged);
    accessLayout->addWidget(m_highContrastCheck);
    accessLayout->addWidget(m_blackTrayIconCheck);
    layout->addWidget(accessGroup);

    // Import/export settings
    QGroupBox *impExpGroup = new QGroupBox(TranslationManager::settingsExportImport());
    QHBoxLayout *impExpLayout = new QHBoxLayout(impExpGroup);
    QPushButton *exportBtn = new QPushButton(TranslationManager::exportSettings());
    connect(exportBtn, &QPushButton::clicked, this, &SettingsDialog::onExportSettings);
    QPushButton *importBtn = new QPushButton(TranslationManager::importSettings());
    connect(importBtn, &QPushButton::clicked, this, &SettingsDialog::onImportSettings);
    impExpLayout->addWidget(exportBtn);
    impExpLayout->addWidget(importBtn);
    impExpLayout->addStretch();
    layout->addWidget(impExpGroup);

#ifdef Q_OS_LINUX
    // Restores Print Screen and removes the per-user integration, then quits.
    QGroupBox *removeGroup = new QGroupBox(TranslationManager::removeFromSystemTitle());
    QHBoxLayout *removeLayout = new QHBoxLayout(removeGroup);
    QPushButton *removeBtn = new QPushButton(TranslationManager::removeFromSystem());
    ThemeColors::setStyleSheet(removeBtn, "color: @danger;");
    connect(removeBtn, &QPushButton::clicked, this, &SettingsDialog::onRemoveFromSystem);
    removeLayout->addWidget(removeBtn);
    removeLayout->addStretch();
    layout->addWidget(removeGroup);
#endif

    layout->addStretch();
    scroll->setWidget(content);
    outerLayout->addWidget(scroll);
    return tab;
}

QWidget* SettingsDialog::createPackagesTab()
{
    QWidget *tab = new QWidget();
    QVBoxLayout *outerLayout = new QVBoxLayout(tab);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    QScrollArea *scroll = new QScrollArea(tab);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QWidget *content = new QWidget(scroll);
    QVBoxLayout *layout = new QVBoxLayout(content);
    layout->setSpacing(10);

    QGroupBox *componentsGroup = new QGroupBox(TranslationManager::tr("componentStatus"));
    QGridLayout *componentsLayout = new QGridLayout(componentsGroup);
    const bool tesseractInstalled = QFileInfo::exists(OcrEngine::tesseractPath());
    const bool tesseractBundled = !bundledTesseractDir().isEmpty();
    const bool ffmpegBundled = !bundledFfmpegDir().isEmpty();
    const bool ffmpegInstalled = ffmpegBundled || !QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty();
#ifdef Q_OS_WIN
    const bool canDownloadComponents = true;
#else
    const bool canDownloadComponents = false;
#endif
    auto addComponentRow = [&](int row, const QString &name, const QString &status, bool canDelete,
                               QLabel **statusPtr, QPushButton **buttonPtr, const QObject *receiver, const char *slot) {
        QLabel *nameLabel = new QLabel(name, componentsGroup);
        QLabel *statusLabel = new QLabel(status, componentsGroup);
        ThemeColors::setStyleSheet(statusLabel, status == TranslationManager::tr("packageInstalled") ? "color: @successSoft;" : "color: @caution;");
        QPushButton *deleteButton = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-delete")), TranslationManager::tr("packageDelete"), componentsGroup);
        deleteButton->setEnabled(canDelete);
        deleteButton->setFixedWidth(82);
        ThemeColors::setStyleSheet(deleteButton, "color: @danger;");
        connect(deleteButton, SIGNAL(clicked()), receiver, slot);
        if (statusPtr) *statusPtr = statusLabel;
        if (buttonPtr) *buttonPtr = deleteButton;
        componentsLayout->addWidget(nameLabel, row, 0);
        componentsLayout->addWidget(statusLabel, row, 1);
        componentsLayout->addWidget(deleteButton, row, 2);
    };
    addComponentRow(0, QStringLiteral("Tesseract OCR:"), tesseractInstalled ? TranslationManager::tr("packageInstalled") : TranslationManager::tr("packageMissing"),
                    tesseractBundled, &m_tesseractStatusLabel, &m_tesseractDeleteButton, this, SLOT(onTesseractComponentAction()));
    addComponentRow(1, QStringLiteral("FFmpeg:"), ffmpegInstalled ? TranslationManager::tr("packageInstalled") : TranslationManager::tr("packageMissing"),
                    ffmpegBundled, &m_ffmpegStatusLabel, &m_ffmpegDeleteButton, this, SLOT(onFfmpegComponentAction()));
    componentsLayout->setColumnStretch(1, 1);
    layout->addWidget(componentsGroup);
#ifdef Q_OS_LINUX
    QPushButton *linuxSetupButton = new QPushButton(TranslationManager::tr("openLinuxDependencySetup"), tab);
    connect(linuxSetupButton, &QPushButton::clicked, this, &SettingsDialog::onOpenLinuxDependencySetup);
    layout->addWidget(linuxSetupButton);
#endif

    QGroupBox *ocrGroup = new QGroupBox(TranslationManager::tr("ocrLanguagePacks"));
    QVBoxLayout *ocrLayout = new QVBoxLayout(ocrGroup);
    QLabel *hint = new QLabel(TranslationManager::tr("ocrPackagesHint"), ocrGroup);
    hint->setWordWrap(true);
    ThemeColors::setStyleSheet(hint, "color: @muted; font-size: 12px;");
    ocrLayout->addWidget(hint);

    m_packageList = new QListWidget(ocrGroup);
    m_packageList->setSelectionMode(QAbstractItemView::NoSelection);
    m_packageList->setMinimumHeight(300);
    ThemeColors::setStyleSheet(m_packageList, R"(
        QListWidget {
            background: @listBackground;
            border: 1px solid @listBorder;
            border-radius: 6px;
            padding: 6px;
        }
        QListWidget::item {
            min-height: 38px;
            border-radius: 4px;
        }
    )");
    ocrLayout->addWidget(m_packageList);

    QHBoxLayout *bulkLayout = new QHBoxLayout();
    m_essentialOcrButton = new QPushButton(TranslationManager::tr("downloadEssentials"), ocrGroup);
    m_deleteSelectedOcrButton = new QPushButton(TranslationManager::tr("deleteSelected"), ocrGroup);
    ThemeColors::setStyleSheet(m_deleteSelectedOcrButton, "color: @danger;");
    connect(m_essentialOcrButton, &QPushButton::clicked, this, &SettingsDialog::onDownloadEssentialOcr);
    connect(m_deleteSelectedOcrButton, &QPushButton::clicked, this, &SettingsDialog::onDeleteSelectedOcr);
    bulkLayout->addWidget(m_essentialOcrButton);
    bulkLayout->addWidget(m_deleteSelectedOcrButton);
    bulkLayout->addStretch();
    ocrLayout->addLayout(bulkLayout);

    m_packageStatusLabel = new QLabel(ocrGroup);
    m_packageStatusLabel->setWordWrap(true);
    ThemeColors::setStyleSheet(m_packageStatusLabel, "color: @muted; font-size: 12px;");
    ocrLayout->addWidget(m_packageStatusLabel);

    layout->addWidget(ocrGroup);
    layout->addStretch();
    scroll->setWidget(content);
    outerLayout->addWidget(scroll);

    refreshPackageStatus();
    return tab;
}

#ifdef Q_OS_LINUX
void SettingsDialog::onOpenLinuxDependencySetup()
{
    FirstRunWizard::showLinuxDependencySetup(this);
    refreshPackageStatus();
}
#endif

QWidget* SettingsDialog::createCaptureTab()
{
    QWidget *tab = new QWidget();
    QVBoxLayout *layout = new QVBoxLayout(tab);

    QGroupBox *fmtGroup = new QGroupBox(TranslationManager::fileFormat());
    QFormLayout *fmtLayout = new QFormLayout(fmtGroup);
    m_formatCombo = new QComboBox();
    m_formatCombo->addItem(TranslationManager::formatPng(), "PNG");
    m_formatCombo->addItem(TranslationManager::formatJpeg(), "JPEG");
    m_formatCombo->addItem(TranslationManager::formatBmp(), "BMP");
    m_formatCombo->setToolTip(TranslationManager::tr("tipFileFormat"));
    fmtLayout->addRow(TranslationManager::tr("formatLabel"), m_formatCombo);

    QHBoxLayout *qLayout = new QHBoxLayout();
    m_qualitySlider = new QSlider(Qt::Horizontal);
    m_qualitySlider->setRange(10, 100);
    m_qualitySpin = new QSpinBox();
    m_qualitySpin->setRange(10, 100);
    m_qualitySpin->setSuffix("%");
    m_qualitySlider->setToolTip(TranslationManager::tr("tipJpegQuality"));
    m_qualitySpin->setToolTip(m_qualitySlider->toolTip());
    connect(m_qualitySlider, &QSlider::valueChanged, m_qualitySpin, &QSpinBox::setValue);
    connect(m_qualitySpin, QOverload<int>::of(&QSpinBox::valueChanged), m_qualitySlider, &QSlider::setValue);
    qLayout->addWidget(m_qualitySlider);
    qLayout->addWidget(m_qualitySpin);
    fmtLayout->addRow(TranslationManager::jpegQuality(), qLayout);

    connect(m_formatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), [this](int idx) {
        bool jpeg = (m_formatCombo->itemData(idx).toString() == "JPEG");
        m_qualitySlider->setEnabled(jpeg);
        m_qualitySpin->setEnabled(jpeg);
        onFilenamePatternChanged(m_filenamePatternEdit ? m_filenamePatternEdit->text() : QString());
    });
    layout->addWidget(fmtGroup);

    QGroupBox *capGroup = new QGroupBox(TranslationManager::captureSettings());
    QFormLayout *capLayout = new QFormLayout(capGroup);
    m_delaySpin = new QSpinBox();
    m_delaySpin->setRange(0, 10000);
    m_delaySpin->setSingleStep(500);
    m_delaySpin->setSuffix(" ms");
    m_delaySpin->setSpecialValueText(TranslationManager::noDelay());
    m_delaySpin->setToolTip(TranslationManager::tr("tipCaptureDelay"));
    capLayout->addRow(TranslationManager::delay(), m_delaySpin);
    m_closeAfterCopyCheck = new QCheckBox(TranslationManager::closeAfterCopy());
    m_closeAfterCopyCheck->setToolTip(TranslationManager::tr("tipCloseAfterCopy"));
    m_instantCopyAfterSelectionCheck = new QCheckBox(TranslationManager::tr("instantCopyAfterSelection"));
    m_instantCopyAfterSelectionCheck->setToolTip(TranslationManager::tr("tipInstantCopyAfterSelection"));
    capLayout->addRow(m_closeAfterCopyCheck);
    capLayout->addRow(m_instantCopyAfterSelectionCheck);
    m_rememberLastAnnotationToolCheck = new QCheckBox(TranslationManager::rememberLastAnnotationTool());
    m_rememberLastAnnotationToolCheck->setToolTip(TranslationManager::rememberLastAnnotationToolHint());
    capLayout->addRow(m_rememberLastAnnotationToolCheck);
    m_autoLockSelectionCheck = new QCheckBox(TranslationManager::tr("autoLockSelection"));
    m_autoLockSelectionCheck->setToolTip(TranslationManager::tr("autoLockSelectionTip"));
    capLayout->addRow(m_autoLockSelectionCheck);
    m_trayClickCombo = new QComboBox();
    m_trayClickCombo->addItem(TranslationManager::tr("trayClickMenu"), "menu");
    m_trayClickCombo->addItem(TranslationManager::tr("trayClickCapture"), "capture");
    m_trayClickCombo->setToolTip(TranslationManager::tr("trayClickTip"));
    capLayout->addRow(TranslationManager::tr("trayClickLabel"), m_trayClickCombo);
    layout->addWidget(capGroup);

    layout->addStretch();
    return tab;
}

QWidget* SettingsDialog::createAppearanceTab()
{
    QWidget *tab = new QWidget();
    QVBoxLayout *layout = new QVBoxLayout(tab);

    QGroupBox *themeGroup = new QGroupBox(TranslationManager::theme());
    QVBoxLayout *themeLayout = new QVBoxLayout(themeGroup);
    m_darkModeCheck = new QCheckBox(TranslationManager::darkMode());
    m_darkModeCheck->setToolTip(TranslationManager::tr("tipDarkMode"));
    connect(m_darkModeCheck, &QCheckBox::toggled, this, &SettingsDialog::onThemeChanged);
    themeLayout->addWidget(m_darkModeCheck);
    layout->addWidget(themeGroup);

    QGroupBox *overlayGroup = new QGroupBox(TranslationManager::overlaySettings());
    QFormLayout *overlayLayout = new QFormLayout(overlayGroup);
    QHBoxLayout *opLayout = new QHBoxLayout();
    m_opacitySlider = new QSlider(Qt::Horizontal);
    m_opacitySlider->setRange(0, 255);
    m_opacitySlider->setTickInterval(25);
    m_opacitySlider->setToolTip(TranslationManager::tr("tipBgOpacity"));
    m_opacityValueLabel = new QLabel("0%");
    m_opacityValueLabel->setFixedWidth(40);
    connect(m_opacitySlider, &QSlider::valueChanged, [this](int val) {
        int pct = qRound(val * 100.0 / 255.0);
        m_opacityValueLabel->setText(QString("%1%").arg(pct));
    });
    opLayout->addWidget(m_opacitySlider);
    opLayout->addWidget(m_opacityValueLabel);
    overlayLayout->addRow(TranslationManager::bgOpacity(), opLayout);
    m_crosshairStyleCombo = new QComboBox();
    m_crosshairStyleCombo->addItem(TranslationManager::crossDash(), "dash");
    m_crosshairStyleCombo->addItem(TranslationManager::crossSolid(), "solid");
    m_crosshairStyleCombo->addItem(TranslationManager::crossNone(), "none");
    m_crosshairStyleCombo->setToolTip(TranslationManager::tr("tipCrosshair"));
    overlayLayout->addRow(TranslationManager::crosshair(), m_crosshairStyleCombo);
    m_captureHintsCheck = new QCheckBox(TranslationManager::showCaptureHints());
    m_captureHintsCheck->setToolTip(TranslationManager::showCaptureHintsTip());
    overlayLayout->addRow(m_captureHintsCheck);
    auto *resetTipsButton = new QPushButton(TranslationManager::tr("tipsReset"));
    resetTipsButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    connect(resetTipsButton, &QPushButton::clicked, this, [resetTipsButton]() {
        OnboardingTips::resetAll();
        resetTipsButton->setText(TranslationManager::tr("tipsResetDone"));
        resetTipsButton->setEnabled(false);
    });
    overlayLayout->addRow(resetTipsButton);
    layout->addWidget(overlayGroup);

    layout->addStretch();
    return tab;
}

QWidget* SettingsDialog::createRecordingTab()
{
    QWidget *tab = new QWidget();
    QVBoxLayout *outerLayout = new QVBoxLayout(tab);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    QScrollArea *scroll = new QScrollArea(tab);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QWidget *content = new QWidget(scroll);
    QVBoxLayout *layout = new QVBoxLayout(content);

    // ── General: applies to GIF and video ──
    QGroupBox *generalGroup = new QGroupBox(TranslationManager::tabGeneral());
    QFormLayout *generalForm = new QFormLayout(generalGroup);
    m_recordingStartDelaySpin = new QSpinBox();
    m_recordingStartDelaySpin->setRange(0, 10);
    m_recordingStartDelaySpin->setSuffix(QStringLiteral(" s"));
    m_recordingStartDelaySpin->setSpecialValueText(TranslationManager::noDelay());
    m_recordingStartDelaySpin->setToolTip(TranslationManager::tr("tipRecordingStartDelay"));
    generalForm->addRow(TranslationManager::tr("recordingStartDelayLabel"), m_recordingStartDelaySpin);
    // Same setting as in the General tab's notification options.
    m_recordingOpenFolderCheck = new QCheckBox(TranslationManager::notificationOpenFolder());
    m_recordingOpenFolderCheck->setToolTip(TranslationManager::tr("tipNotificationOpenFolder"));
    generalForm->addRow(QString(), m_recordingOpenFolderCheck);
    if (m_notificationOpenFolderCheck) {
        connect(m_recordingOpenFolderCheck, &QCheckBox::toggled,
                m_notificationOpenFolderCheck, &QCheckBox::setChecked);
        connect(m_notificationOpenFolderCheck, &QCheckBox::toggled,
                m_recordingOpenFolderCheck, &QCheckBox::setChecked);
    }
    m_recordingCopyToClipboardCheck = new QCheckBox(TranslationManager::tr("recCopyToClipboard"));
    m_recordingCopyToClipboardCheck->setToolTip(TranslationManager::tr("tipRecCopyToClipboard"));
    generalForm->addRow(QString(), m_recordingCopyToClipboardCheck);
    layout->addWidget(generalGroup);

    auto fillPresetCombo = [](QComboBox *combo) {
        for (RecordingQualityPreset preset : selectableRecordingQualityPresets())
            combo->addItem(recordingQualityPresetName(preset), static_cast<int>(preset));
        // Always offered, so the values can be edited again after a preset.
        combo->addItem(recordingQualityPresetName(RecordingQualityPreset::Custom),
                       static_cast<int>(RecordingQualityPreset::Custom));
        combo->setItemData(combo->count() - 1, TranslationManager::tr("recCustomQualityTip"),
                           Qt::ToolTipRole);
        combo->setToolTip(TranslationManager::tr("tipRecQualityPreset"));
    };

    // ── GIF ──
    QGroupBox *recGroup = new QGroupBox(TranslationManager::gifSettings());
    QFormLayout *recForm = new QFormLayout(recGroup);
    m_gifQualityPresetCombo = new QComboBox();
    fillPresetCombo(m_gifQualityPresetCombo);
    recForm->addRow(TranslationManager::tr("recQualityPresetLabel"), m_gifQualityPresetCombo);

    m_recordingFpsSpin = new QSpinBox();
    m_recordingFpsSpin->setRange(1, gifRecordingFpsLimit());
    m_recordingFpsSpin->setSuffix(QStringLiteral(" fps"));
    m_recordingFpsSpin->setValue(DefaultGifFps);
    m_recordingFpsSpin->setToolTip(TranslationManager::tr("tipGifFps"));
    recForm->addRow(TranslationManager::gifFpsLabel(), m_recordingFpsSpin);

    m_gifSizePresetCombo = new QComboBox();
    for (RecordingQualityPreset preset : selectableRecordingQualityPresets()) {
        const int side = gifQualityValues(preset).maxSide;
        m_gifSizePresetCombo->addItem(QStringLiteral("%1 px").arg(side), side);
    }
    m_gifSizePresetCombo->setToolTip(TranslationManager::tr("tipGifSizePreset"));
    recForm->addRow(TranslationManager::tr("recMaxSideLabel"), m_gifSizePresetCombo);

    m_recordingLoopCombo = new QComboBox();
    m_recordingLoopCombo->addItem(TranslationManager::recordingLoopInfinite(), 0);
    m_recordingLoopCombo->addItem(QStringLiteral("1"), 1);
    m_recordingLoopCombo->addItem(QStringLiteral("2"), 2);
    m_recordingLoopCombo->addItem(QStringLiteral("3"), 3);
    m_recordingLoopCombo->addItem(QStringLiteral("5"), 5);
    m_recordingLoopCombo->addItem(QStringLiteral("10"), 10);
    m_recordingLoopCombo->setToolTip(TranslationManager::tr("tipGifLoop"));
    recForm->addRow(TranslationManager::recordingLoop(), m_recordingLoopCombo);

    m_recordingMaxSecSpin = new QSpinBox();
    m_recordingMaxSecSpin->setRange(0, 600);
    m_recordingMaxSecSpin->setSuffix(QStringLiteral(" s"));
    m_recordingMaxSecSpin->setSpecialValueText(TranslationManager::recordingUnlimited());
    m_recordingMaxSecSpin->setValue(DefaultGifMaxSeconds);
    m_recordingMaxSecSpin->setToolTip(TranslationManager::tr("tipGifMaxSeconds"));
    recForm->addRow(TranslationManager::recordingMaxTime(), m_recordingMaxSecSpin);
    layout->addWidget(recGroup);

    // ── Video ──
    QGroupBox *videoGroup = new QGroupBox(TranslationManager::videoRecordingTitle());
    QFormLayout *videoForm = new QFormLayout(videoGroup);
    m_videoQualityPresetCombo = new QComboBox();
    fillPresetCombo(m_videoQualityPresetCombo);
    videoForm->addRow(TranslationManager::tr("recQualityPresetLabel"), m_videoQualityPresetCombo);

    m_videoMaxSecSpin = new QSpinBox();
    m_videoMaxSecSpin->setRange(0, 3600);
    m_videoMaxSecSpin->setSuffix(QStringLiteral(" s"));
    m_videoMaxSecSpin->setSpecialValueText(TranslationManager::recordingUnlimited());
    m_videoMaxSecSpin->setValue(DefaultVideoMaxSeconds);
    m_videoMaxSecSpin->setToolTip(TranslationManager::tr("tipVideoMaxSeconds"));
    videoForm->addRow(TranslationManager::recordingMaxTime(), m_videoMaxSecSpin);

    m_videoHardwareEncodingCheck = new QCheckBox(TranslationManager::tr("recHardwareEncoding"));
    m_videoHardwareEncodingCheck->setToolTip(TranslationManager::tr("tipRecHardwareEncoding"));
    videoForm->addRow(QString(), m_videoHardwareEncodingCheck);

    QToolButton *advancedToggle = new QToolButton(videoGroup);
    m_videoAdvancedToggle = advancedToggle;
    advancedToggle->setText(TranslationManager::tr("recAdvancedOptions"));
    advancedToggle->setCheckable(true);
    advancedToggle->setChecked(false);
    advancedToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advancedToggle->setArrowType(Qt::RightArrow);
    advancedToggle->setAutoRaise(true);
    videoForm->addRow(advancedToggle);

    QWidget *advanced = new QWidget(videoGroup);
    QFormLayout *advancedForm = new QFormLayout(advanced);
    advancedForm->setContentsMargins(16, 0, 0, 0);

    m_videoCrfSpin = new QSpinBox();
    m_videoCrfSpin->setRange(MinVideoCrf, MaxVideoCrf);
    m_videoCrfSpin->setValue(DefaultVideoCrf);
    m_videoCrfSpin->setToolTip(TranslationManager::videoCrfHint());
    advancedForm->addRow(TranslationManager::videoQualityCrf(), m_videoCrfSpin);

    m_videoFpsSpin = new QSpinBox();
    m_videoFpsSpin->setRange(1, videoRecordingFpsLimit());
    m_videoFpsSpin->setSuffix(QStringLiteral(" fps"));
    m_videoFpsSpin->setValue(DefaultVideoFps);
    m_videoFpsSpin->setToolTip(TranslationManager::tr("tipVideoFps"));
    advancedForm->addRow(TranslationManager::videoFpsLabel(), m_videoFpsSpin);

    m_videoDesktopAudioCheck = new QCheckBox(TranslationManager::audioSystemLoopback());
    m_videoDesktopAudioCheck->setToolTip(TranslationManager::tr("tipVideoDesktopAudio"));
    advancedForm->addRow(TranslationManager::audioMode(), m_videoDesktopAudioCheck);

    m_videoDesktopAudioDeviceCombo = new QComboBox(advanced);
    m_videoDesktopAudioDeviceCombo->addItem(TranslationManager::audioSystemLoopback(),
                                            defaultDesktopAudioDevice());
#ifdef Q_OS_WIN
    // Loopback sources (Stereo Mix, ...) by DirectShow name, enumerated off
    // the GUI thread; the list fills in from the cache and after a refresh.
    requestDshowAudioDevices(ComponentPaths::ffmpegPath(), m_videoDesktopAudioDeviceCombo,
                             [combo = m_videoDesktopAudioDeviceCombo](const QList<DshowAudioDevice> &devices) {
        QSignalBlocker blocker(combo);
        for (const QString &device : dshowDesktopAudioDevices(devices)) {
            if (combo->findData(device) < 0)
                combo->addItem(device, device);
        }
        if (combo->currentIndex() <= 0) {
            const QSettings settings("EShot", "EShot");
            const int saved = combo->findData(
                settings.value("videoDesktopAudioDevice", defaultDesktopAudioDevice()).toString());
            if (saved > 0)
                combo->setCurrentIndex(saved);
        }
    });
#endif
    auto *desktopDeviceLabel = new QLabel(TranslationManager::audioSource(), advanced);
    advancedForm->addRow(desktopDeviceLabel, m_videoDesktopAudioDeviceCombo);

    QWidget *desktopVolumeRow = new QWidget(advanced);
    QHBoxLayout *desktopVolumeLayout = new QHBoxLayout(desktopVolumeRow);
    desktopVolumeLayout->setContentsMargins(0, 0, 0, 0);
    desktopVolumeLayout->setSpacing(8);
    m_videoDesktopVolumeSlider = new QSlider(Qt::Horizontal, desktopVolumeRow);
    m_videoDesktopVolumeSlider->setRange(0, 100);
    m_videoDesktopVolumeSlider->setValue(80);
    m_videoDesktopVolumeSpin = new QSpinBox(desktopVolumeRow);
    m_videoDesktopVolumeSpin->setRange(0, 100);
    m_videoDesktopVolumeSpin->setSuffix(QStringLiteral("%"));
    m_videoDesktopVolumeSpin->setFixedWidth(72);
    m_videoDesktopVolumeSlider->setToolTip(TranslationManager::tr("tipVideoDesktopVolume"));
    m_videoDesktopVolumeSpin->setToolTip(m_videoDesktopVolumeSlider->toolTip());
    connect(m_videoDesktopVolumeSlider, &QSlider::valueChanged, m_videoDesktopVolumeSpin, &QSpinBox::setValue);
    connect(m_videoDesktopVolumeSpin, qOverload<int>(&QSpinBox::valueChanged), m_videoDesktopVolumeSlider, &QSlider::setValue);
    desktopVolumeLayout->addWidget(m_videoDesktopVolumeSlider);
    desktopVolumeLayout->addWidget(m_videoDesktopVolumeSpin);
    auto *desktopVolumeLabel = new QLabel(TranslationManager::tr("desktopVolumeLabel"), advanced);
    advancedForm->addRow(desktopVolumeLabel, desktopVolumeRow);

    m_videoMicrophoneCheck = new QCheckBox(TranslationManager::audioMicrophone());
    m_videoMicrophoneCheck->setToolTip(TranslationManager::tr("tipVideoMicrophone"));
    advancedForm->addRow(QString(), m_videoMicrophoneCheck);

    m_videoMicrophoneDeviceCombo = new QComboBox(advanced);
    MicrophoneSelector::refresh(m_videoMicrophoneDeviceCombo,
                                m_settings->value("videoMicrophoneDevice", "default").toString());
    m_videoMicrophoneDeviceCombo->setToolTip(TranslationManager::tr("tipVideoMicrophoneDevice"));
    auto *microphoneDeviceLabel = new QLabel(TranslationManager::audioSource(), advanced);
    advancedForm->addRow(microphoneDeviceLabel, m_videoMicrophoneDeviceCombo);

    QWidget *micVolumeRow = new QWidget(advanced);
    QHBoxLayout *micVolumeLayout = new QHBoxLayout(micVolumeRow);
    micVolumeLayout->setContentsMargins(0, 0, 0, 0);
    micVolumeLayout->setSpacing(8);
    m_videoMicrophoneVolumeSlider = new QSlider(Qt::Horizontal, micVolumeRow);
    m_videoMicrophoneVolumeSlider->setRange(0, 100);
    m_videoMicrophoneVolumeSlider->setValue(80);
    m_videoMicrophoneVolumeSpin = new QSpinBox(micVolumeRow);
    m_videoMicrophoneVolumeSpin->setRange(0, 100);
    m_videoMicrophoneVolumeSpin->setSuffix(QStringLiteral("%"));
    m_videoMicrophoneVolumeSpin->setFixedWidth(72);
    m_videoMicrophoneVolumeSlider->setToolTip(TranslationManager::tr("tipVideoMicrophoneVolume"));
    m_videoMicrophoneVolumeSpin->setToolTip(m_videoMicrophoneVolumeSlider->toolTip());
    connect(m_videoMicrophoneVolumeSlider, &QSlider::valueChanged, m_videoMicrophoneVolumeSpin, &QSpinBox::setValue);
    connect(m_videoMicrophoneVolumeSpin, qOverload<int>(&QSpinBox::valueChanged), m_videoMicrophoneVolumeSlider, &QSlider::setValue);
    micVolumeLayout->addWidget(m_videoMicrophoneVolumeSlider);
    micVolumeLayout->addWidget(m_videoMicrophoneVolumeSpin);
    auto *microphoneVolumeLabel = new QLabel(TranslationManager::tr("microphoneVolumeLabel"), advanced);
    advancedForm->addRow(microphoneVolumeLabel, micVolumeRow);

    videoForm->addRow(advanced);
    advanced->setVisible(false);
    m_videoAdvanced = advanced;
    connect(advancedToggle, &QToolButton::toggled, this, [advanced, advancedToggle](bool open) {
        advanced->setVisible(open);
        advancedToggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    });

    auto updateDesktopAudioState = [desktopVolumeLabel, desktopVolumeRow, desktopDeviceLabel, this](bool enabled) {
        desktopVolumeLabel->setEnabled(enabled);
        desktopVolumeRow->setEnabled(enabled);
        desktopDeviceLabel->setEnabled(enabled);
        if (m_videoDesktopAudioDeviceCombo)
            m_videoDesktopAudioDeviceCombo->setEnabled(enabled);
    };
    auto updateMicrophoneState = [microphoneDeviceLabel, microphoneVolumeLabel,
                                  micVolumeRow, this](bool enabled) {
        microphoneDeviceLabel->setEnabled(enabled);
        microphoneVolumeLabel->setEnabled(enabled);
        if (m_videoMicrophoneDeviceCombo)
            m_videoMicrophoneDeviceCombo->setEnabled(enabled);
        micVolumeRow->setEnabled(enabled);
    };
    connect(m_videoDesktopAudioCheck, &QCheckBox::toggled, this, updateDesktopAudioState);
    connect(m_videoMicrophoneCheck, &QCheckBox::toggled, this, updateMicrophoneState);
    updateDesktopAudioState(m_videoDesktopAudioCheck->isChecked());
    updateMicrophoneState(m_videoMicrophoneCheck->isChecked());
    layout->addWidget(videoGroup);

    // Presets write the override fields; edited overrides show "Custom".
    connect(m_gifQualityPresetCombo, qOverload<int>(&QComboBox::activated), this, [this](int index) {
        const auto preset = static_cast<RecordingQualityPreset>(m_gifQualityPresetCombo->itemData(index).toInt());
        const GifQualityValues previous{m_gifSizePresetCombo->currentData().toInt(), m_recordingFpsSpin->value()};
        if (m_gifQualityCustomChosen || gifQualityPresetFor(previous.maxSide, previous.fps) == RecordingQualityPreset::Custom)
            m_customGif = previous;
        m_gifQualityCustomChosen = preset == RecordingQualityPreset::Custom;
        if (m_gifQualityCustomChosen) {
            if (m_customGif) {
                selectGifMaxSide(m_gifSizePresetCombo, m_customGif->maxSide);
                m_recordingFpsSpin->setValue(m_customGif->fps);
            }
            m_recordingFpsSpin->setFocus(Qt::OtherFocusReason);
            syncRecordingQualityPresets();
            return;
        }
        const GifQualityValues values = gifQualityValues(preset);
        m_recordingFpsSpin->setValue(values.fps);
        const int sideIndex = m_gifSizePresetCombo->findData(values.maxSide);
        if (sideIndex >= 0)
            m_gifSizePresetCombo->setCurrentIndex(sideIndex);
        syncRecordingQualityPresets();
    });
    connect(m_videoQualityPresetCombo, qOverload<int>(&QComboBox::activated), this, [this](int index) {
        const auto preset = static_cast<RecordingQualityPreset>(m_videoQualityPresetCombo->itemData(index).toInt());
        const VideoQualityValues previous{m_videoCrfSpin->value(), m_videoFpsSpin->value()};
        if (m_videoQualityCustomChosen || videoQualityPresetFor(previous.crf, previous.fps) == RecordingQualityPreset::Custom)
            m_customVideo = previous;
        m_videoQualityCustomChosen = preset == RecordingQualityPreset::Custom;
        if (m_videoQualityCustomChosen) {
            if (m_customVideo) {
                m_videoCrfSpin->setValue(m_customVideo->crf);
                m_videoFpsSpin->setValue(m_customVideo->fps);
            }
            // CRF and FPS live under the advanced options; open them.
            if (m_videoAdvancedToggle)
                m_videoAdvancedToggle->setChecked(true);
            m_videoCrfSpin->setFocus(Qt::OtherFocusReason);
            syncRecordingQualityPresets();
            return;
        }
        const VideoQualityValues values = videoQualityValues(preset);
        m_videoCrfSpin->setValue(values.crf);
        m_videoFpsSpin->setValue(values.fps);
        syncRecordingQualityPresets();
    });
    auto sync = [this]() { syncRecordingQualityPresets(); };
    connect(m_recordingFpsSpin, qOverload<int>(&QSpinBox::valueChanged), this, sync);
    connect(m_gifSizePresetCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, sync);
    connect(m_videoCrfSpin, qOverload<int>(&QSpinBox::valueChanged), this, sync);
    connect(m_videoFpsSpin, qOverload<int>(&QSpinBox::valueChanged), this, sync);

    layout->addStretch();
    scroll->setWidget(content);
    outerLayout->addWidget(scroll);
    return tab;
}

// Shows the preset matching the override fields, or "Custom" when they
// match none or Custom was chosen.
void SettingsDialog::syncRecordingQualityPresets()
{
    auto show = [](QComboBox *combo, RecordingQualityPreset preset) {
        if (!combo)
            return;
        QSignalBlocker blocker(combo);
        combo->setCurrentIndex(qMax(0, combo->findData(static_cast<int>(preset))));
    };
    if (m_recordingFpsSpin && m_gifSizePresetCombo)
        show(m_gifQualityPresetCombo, m_gifQualityCustomChosen
                 ? RecordingQualityPreset::Custom
                 : gifQualityPresetFor(m_gifSizePresetCombo->currentData().toInt(),
                                       m_recordingFpsSpin->value()));
    if (m_videoCrfSpin && m_videoFpsSpin)
        show(m_videoQualityPresetCombo, m_videoQualityCustomChosen
                 ? RecordingQualityPreset::Custom
                 : videoQualityPresetFor(m_videoCrfSpin->value(), m_videoFpsSpin->value()));
}

void SettingsDialog::showRecordingTab()
{
    if (m_tabs && m_recordingTab)
        m_tabs->setCurrentWidget(m_recordingTab);
}

QWidget* SettingsDialog::createInterfaceTab()
{
    QWidget *tab = new QWidget();
    QVBoxLayout *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);

    m_rememberSettingsWindowSizeCheck = new QCheckBox(
        TranslationManager::tr("rememberSettingsWindowSize"), tab);
    layout->addWidget(m_rememberSettingsWindowSizeCheck);

    QGroupBox *visualSearchGroup = new QGroupBox(TranslationManager::visualSearchTitle());
    QFormLayout *visualSearchLayout = new QFormLayout(visualSearchGroup);
    m_visualSearchProviderCombo = new QComboBox(visualSearchGroup);
    m_visualSearchProviderCombo->addItem(TranslationManager::visualSearchGoogleLens(), QStringLiteral("google"));
    m_visualSearchProviderCombo->addItem(TranslationManager::visualSearchYandexImages(), QStringLiteral("yandex"));
    visualSearchLayout->addRow(TranslationManager::visualSearchProvider(), m_visualSearchProviderCombo);
    QLabel *visualSearchPrivacy = new QLabel(TranslationManager::tr("visualSearchPrivacy")
                                            + QStringLiteral(" (Uguu.se / TmpFiles.org)"), visualSearchGroup);
    visualSearchPrivacy->setWordWrap(true);
    ThemeColors::setStyleSheet(visualSearchPrivacy, "color: @muted; font-size: 12px;");
    visualSearchLayout->addRow(visualSearchPrivacy);
    layout->addWidget(visualSearchGroup);

    QGroupBox *toolsGroup = new QGroupBox(TranslationManager::toolbarVisibility());
    QVBoxLayout *toolsLayout = new QVBoxLayout(toolsGroup);
    toolsLayout->setContentsMargins(10, 10, 10, 10);
    toolsLayout->setSpacing(8);

    QLabel *infoLabel = new QLabel(TranslationManager::toolbarDesc());
    infoLabel->setWordWrap(true);
    ThemeColors::setStyleSheet(infoLabel, "color: @muted; font-size: 12px;");
    toolsLayout->addWidget(infoLabel);

    auto configureList = [](QListWidget *list) {
        list->setAlternatingRowColors(false);
        list->setSelectionMode(QAbstractItemView::NoSelection);
        list->setFocusPolicy(Qt::NoFocus);
        list->setIconSize(QSize(18, 18));
        list->setSpacing(1);
        list->setMinimumHeight(300);
        list->setMaximumHeight(330);
        ThemeColors::setStyleSheet(list, R"(
        QListWidget {
            background: @listBackground;
            border: 1px solid @listBorder;
            border-radius: 6px;
            padding: 6px;
        }
        QListWidget::item {
            min-height: 24px;
            border-radius: 4px;
            padding: 2px 6px;
        }
        QListWidget::item:hover {
            background: @listHover;
        }
        QListWidget::indicator {
            width: 16px;
            height: 16px;
        }
    )");
    };

    auto addOption = [](QListWidget *list, const QString &category, const QString &key, const QString &label, const QString &iconPath) {
        QListWidgetItem *item = new QListWidgetItem(cleanToolLabel(label));
        if (!iconPath.isEmpty())
            item->setIcon(ThemeColors::iconForTheme(QIcon(iconPath), QSize(18, 18)));
        item->setData(Qt::UserRole, key);
        item->setData(Qt::UserRole + 1, category);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        list->addItem(item);
    };

    struct ToolInfo { QString key; QString label; QString icon; };
    QVector<ToolInfo> tools = {
        {"Pen",         TranslationManager::toolListPen(),       ":/icons/pen.svg"},
        {"Arrow",       TranslationManager::toolListArrow(),     ":/icons/arrow.svg"},
        {"Line",        TranslationManager::toolListLine(),      ":/icons/line.svg"},
        {"Rectangle",   TranslationManager::toolListRect(),      ":/icons/rectangle.svg"},
        {"SemiRect",    TranslationManager::toolListSemiRect(),  ":/icons/semirect.svg"},
        {"Circle",      TranslationManager::toolListCircle(),    ":/icons/circle.svg"},
        {"Text",        TranslationManager::toolListText(),      ":/icons/text.svg"},
        {"Highlighter", TranslationManager::toolListHighlight(), ":/icons/highlighter.svg"},
        {"Blur",        TranslationManager::toolListBlur(),      ":/icons/blur.svg"},
        {"Pixelate",    TranslationManager::toolListPixelate(),  ":/icons/pixelate.svg"},
        {"Counter",     TranslationManager::toolListCounter(),   ":/icons/counter.svg"},
        {"Eraser",      TranslationManager::toolListEraser(),    ":/icons/eraser.svg"},
    };

    QVector<ToolInfo> controls = {
        {"Color",         TranslationManager::toolColor(),                    ":/icons/color.svg"},
        {"Eyedropper",    TranslationManager::toolEyedropper(),               ":/icons/eyedropper.svg"},
        {"Lock",          TranslationManager::actionLock(),                   ":/icons/lock_open.svg"},
        {"Undo",          TranslationManager::toolUndo(),                     ":/icons/undo.svg"},
        {"Redo",          TranslationManager::toolRedo(),                     ":/icons/redo.svg"},
        {"Ocr",           TranslationManager::actionOcr(),                    ":/icons/ocr.svg"},
        {"Upload",        TranslationManager::uploadToService(),              ":/icons/upload.svg"},
        {"GoogleLens",    TranslationManager::visualSearchAction(),           ":/icons/search.svg"},
        {"Video",         TranslationManager::tr("toolRecord"),               ":/icons/video.svg"},
    };

    QWidget *columns = new QWidget(toolsGroup);
    QHBoxLayout *columnsLayout = new QHBoxLayout(columns);
    columnsLayout->setContentsMargins(0, 0, 0, 0);
    columnsLayout->setSpacing(10);

    auto makeColumn = [&](const QString &title, QListWidget **listPtr) {
        QWidget *column = new QWidget(columns);
        QVBoxLayout *columnLayout = new QVBoxLayout(column);
        columnLayout->setContentsMargins(0, 0, 0, 0);
        columnLayout->setSpacing(5);

        QLabel *titleLabel = new QLabel(title, column);
        ThemeColors::setStyleSheet(titleLabel, "color: @accentText; font-weight: 600; font-size: 12px;");
        columnLayout->addWidget(titleLabel);

        *listPtr = new QListWidget(column);
        configureList(*listPtr);
        columnLayout->addWidget(*listPtr);
        return column;
    };

    QWidget *drawingColumn = makeColumn(TranslationManager::drawingTools(), &m_toolVisibilityList);
    QWidget *controlColumn = makeColumn(TranslationManager::bottomToolbarControls(), &m_toolbarControlVisibilityList);
    columnsLayout->addWidget(drawingColumn, 1);
    columnsLayout->addWidget(controlColumn, 1);

    for (const auto &t : tools) {
        addOption(m_toolVisibilityList, QStringLiteral("tool"), t.key, t.label, t.icon);
    }
    for (const auto &c : controls) {
        addOption(m_toolbarControlVisibilityList, QStringLiteral("control"), c.key, c.label, c.icon);
    }

    toolsLayout->addWidget(columns);

    QHBoxLayout *selBtnLayout = new QHBoxLayout();
    selBtnLayout->setSpacing(8);
    QPushButton *selectAllBtn   = new QPushButton(TranslationManager::selectAll());
    QPushButton *deselectAllBtn = new QPushButton(TranslationManager::deselectAll());
    connect(selectAllBtn,   &QPushButton::clicked, this, &SettingsDialog::onSelectAllTools);
    connect(deselectAllBtn, &QPushButton::clicked, this, &SettingsDialog::onDeselectAllTools);
    selBtnLayout->addWidget(selectAllBtn);
    selBtnLayout->addWidget(deselectAllBtn);
    selBtnLayout->addStretch();
    toolsLayout->addLayout(selBtnLayout);

    layout->addWidget(toolsGroup);
    layout->addStretch();
    return tab;
}

QWidget* SettingsDialog::createHotkeyTab()
{
    QWidget *tab = new QWidget();
    QVBoxLayout *outerLayout = new QVBoxLayout(tab);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    QScrollArea *scroll = new QScrollArea(tab);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QWidget *content = new QWidget(scroll);
    QVBoxLayout *layout = new QVBoxLayout(content);
    layout->setSpacing(12);

    QGroupBox *group = new QGroupBox(TranslationManager::hotkeyTitle());
    QVBoxLayout *gl = new QVBoxLayout(group);

    QLabel *desc = new QLabel(TranslationManager::hotkeyDesc());
    desc->setWordWrap(true);
    ThemeColors::setStyleSheet(desc, "color: @secondary; font-size: 12px;");
    gl->addWidget(desc);

    m_hotkeyEdit = new QKeySequenceEdit();
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    m_hotkeyEdit->setMaximumSequenceLength(1);
#endif
    m_hotkeyEdit->setMinimumHeight(40);
    ThemeColors::setStyleSheet(m_hotkeyEdit, R"(
        QKeySequenceEdit {
            font-size: 14px;
            font-weight: bold;
            padding: 6px 12px;
            border: 2px solid #0078D4;
            border-radius: 6px;
            background: @inputBackground;
            color: @inputText;
        }
        QKeySequenceEdit:focus { border-color: #1a8cff; }
        QKeySequenceEdit[hotkeyConflict="true"] { border-color: @warning; }
    )");
    connect(m_hotkeyEdit, &QKeySequenceEdit::keySequenceChanged,
            this, &SettingsDialog::onHotkeyChanged);
    gl->addWidget(m_hotkeyEdit);

    m_hotkeyStatusLabel = new QLabel(TranslationManager::hotkeyValid());
    ThemeColors::setStyleSheet(m_hotkeyStatusLabel, "color: @success; font-size: 12px;");
    gl->addWidget(m_hotkeyStatusLabel);

    // Inline duplicate warnings, shown under the field that repeats a key.
    m_globalHotkeyFields.clear();
    auto makeConflictLabel = []() {
        auto *label = new QLabel();
        label->setWordWrap(true);
        ThemeColors::setStyleSheet(label, "color: @warning; font-size: 12px;");
        label->hide();
        return label;
    };
    auto withConflictLabel = [](QKeySequenceEdit *edit, QLabel *label) {
        auto *field = new QWidget();
        auto *fieldLayout = new QVBoxLayout(field);
        fieldLayout->setContentsMargins(0, 0, 0, 0);
        fieldLayout->setSpacing(2);
        fieldLayout->addWidget(edit);
        fieldLayout->addWidget(label);
        return field;
    };
    auto addGlobalHotkeyField = [this](int id, QKeySequenceEdit *edit, const QString &name,
                                       QLabel *label) {
        m_globalHotkeyFields.append(GlobalHotkeyField{id, edit, name, label});
        connect(edit, &QKeySequenceEdit::keySequenceChanged,
                this, [this]() { updateHotkeyConflictUi(); });
    };
    QLabel *captureConflictLabel = makeConflictLabel();
    gl->addWidget(captureConflictLabel);
    addGlobalHotkeyField(HotkeyManager::HOTKEY_CAPTURE, m_hotkeyEdit,
                         TranslationManager::hotkeyTitle(), captureConflictLabel);

    m_printScreenConflictLabel = new QLabel(printScreenConflictMessage());
    m_printScreenConflictLabel->setWordWrap(true);
    ThemeColors::setStyleSheet(m_printScreenConflictLabel,
        "background: rgba(255, 193, 7, 0.14); color: @bannerText; "
        "border: 1px solid rgba(255, 193, 7, 0.45); border-radius: 6px; "
        "padding: 8px; font-size: 12px;");
    gl->addWidget(m_printScreenConflictLabel);

    m_printScreenFixButton = new QPushButton(printScreenConflictFixText());
    connect(m_printScreenFixButton, &QPushButton::clicked,
            this, &SettingsDialog::onDisableWindowsPrintScreenSnipping);
    gl->addWidget(m_printScreenFixButton);

#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    const LinuxDesktopEnvironment desktop = LinuxDesktopIntegration::detect(
        qEnvironmentVariable("XDG_CURRENT_DESKTOP"),
        qEnvironmentVariable("XDG_SESSION_DESKTOP"));
    const QString bindingText = desktop == LinuxDesktopEnvironment::Gnome
        ? TranslationManager::tr("linuxPrintScreenGnome")
        : desktop == LinuxDesktopEnvironment::Kde
            ? TranslationManager::tr("linuxPrintScreenKde")
            : TranslationManager::tr("linuxPrintScreenDesktop");
    m_linuxPrintScreenBindingButton = new QPushButton(bindingText);
    connect(m_linuxPrintScreenBindingButton, &QPushButton::clicked,
            this, &SettingsDialog::onRequestLinuxPrintScreenBinding);
    gl->addWidget(m_linuxPrintScreenBindingButton);
#endif

    QPushButton *resetHkBtn = new QPushButton(TranslationManager::hotkeyReset());
    ThemeColors::setStyleSheet(resetHkBtn, "color: @muted;");
    connect(resetHkBtn, &QPushButton::clicked, [this]() {
        m_hotkeyEdit->setKeySequence(QKeySequence(Qt::Key_Print));
    });
    gl->addWidget(resetHkBtn);

    QGroupBox *actionGroup = new QGroupBox(TranslationManager::tr("directCaptureHotkeys"));
    QFormLayout *actionHotkeyLayout = new QFormLayout(actionGroup);
    auto makeRecordingHotkeyEdit = []() {
        auto *edit = new QKeySequenceEdit();
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        edit->setMaximumSequenceLength(1);
#endif
        edit->setMinimumHeight(32);
        ThemeColors::setStyleSheet(edit, R"(
            QKeySequenceEdit {
                padding: 5px 10px;
                border: 1px solid @inputBorder;
                border-radius: 5px;
                background: @inputBackground;
                color: @inputText;
            }
            QKeySequenceEdit:focus { border-color: #1a8cff; }
            QKeySequenceEdit[hotkeyConflict="true"] { border-color: @warning; }
        )");
        return edit;
    };
    m_instantCaptureHotkeyEdit = makeRecordingHotkeyEdit();
    m_gifCaptureHotkeyEdit = makeRecordingHotkeyEdit();
    m_videoCaptureHotkeyEdit = makeRecordingHotkeyEdit();
    m_screenCaptureHotkeyEdit = makeRecordingHotkeyEdit();
    m_screenCaptureHotkeyEdit->setToolTip(TranslationManager::tr("tipScreenNowHotkey"));
    m_lastRegionHotkeyEdit = makeRecordingHotkeyEdit();
    m_lastRegionHotkeyEdit->setToolTip(TranslationManager::tr("tipLastRegionHotkey"));
    if (windowCaptureSupported())
        m_windowCaptureHotkeyEdit = makeRecordingHotkeyEdit();
    m_instantCaptureHotkeyEdit->setToolTip(TranslationManager::tr("tipInstantCaptureHotkey"));
    m_gifCaptureHotkeyEdit->setToolTip(TranslationManager::tr("tipGifCaptureHotkey"));
    m_videoCaptureHotkeyEdit->setToolTip(TranslationManager::tr("tipVideoCaptureHotkey"));
    auto addActionHotkeyRow = [&](int id, const QString &label, const QString &name,
                                  QKeySequenceEdit *edit) {
        QLabel *conflictLabel = makeConflictLabel();
        actionHotkeyLayout->addRow(label, withConflictLabel(edit, conflictLabel));
        addGlobalHotkeyField(id, edit, name, conflictLabel);
    };
    if (m_windowCaptureHotkeyEdit) {
        m_windowCaptureHotkeyEdit->setToolTip(TranslationManager::tr("tipWindowCaptureHotkey"));
        addActionHotkeyRow(HotkeyManager::HOTKEY_WINDOW_CAPTURE, TranslationManager::tr("hotkeyWindowLabel"),
                           TranslationManager::trayWindowCapture(), m_windowCaptureHotkeyEdit);
    }
    addActionHotkeyRow(HotkeyManager::HOTKEY_SCREEN_CAPTURE, TranslationManager::tr("hotkeyScreenNowLabel"),
                       labelName(TranslationManager::tr("hotkeyScreenNowLabel")), m_screenCaptureHotkeyEdit);
    addActionHotkeyRow(HotkeyManager::HOTKEY_LAST_REGION_CAPTURE, TranslationManager::tr("hotkeyLastRegionLabel"),
                       labelName(TranslationManager::tr("hotkeyLastRegionLabel")), m_lastRegionHotkeyEdit);
    addActionHotkeyRow(HotkeyManager::HOTKEY_INSTANT_CAPTURE, TranslationManager::tr("hotkeyInstantRegionLabel"),
                       labelName(TranslationManager::tr("hotkeyInstantRegionLabel")), m_instantCaptureHotkeyEdit);
    addActionHotkeyRow(HotkeyManager::HOTKEY_GIF_CAPTURE, QStringLiteral("GIF:"),
                       QStringLiteral("GIF"), m_gifCaptureHotkeyEdit);
    addActionHotkeyRow(HotkeyManager::HOTKEY_VIDEO_CAPTURE, TranslationManager::tr("hotkeyVideoLabel"),
                       labelName(TranslationManager::tr("hotkeyVideoLabel")), m_videoCaptureHotkeyEdit);
    gl->addWidget(actionGroup);

    QGroupBox *recordingGroup = new QGroupBox(TranslationManager::videoRecordingTitle());
    QFormLayout *recordingHotkeyLayout = new QFormLayout(recordingGroup);
    m_recordingPauseHotkeyEdit = makeRecordingHotkeyEdit();
    m_recordingStopHotkeyEdit = makeRecordingHotkeyEdit();
    m_recordingCancelHotkeyEdit = makeRecordingHotkeyEdit();
    auto addRecordingHotkeyRow = [&](int id, const QString &label, QKeySequenceEdit *edit) {
        QLabel *conflictLabel = makeConflictLabel();
        recordingHotkeyLayout->addRow(label, withConflictLabel(edit, conflictLabel));
        addGlobalHotkeyField(id, edit,
                             QStringLiteral("%1 / %2").arg(TranslationManager::videoRecordingTitle(), label),
                             conflictLabel);
    };
    addRecordingHotkeyRow(HotkeyManager::HOTKEY_RECORDING_PAUSE,
                          TranslationManager::recordingPauseResume(), m_recordingPauseHotkeyEdit);
    addRecordingHotkeyRow(HotkeyManager::HOTKEY_RECORDING_STOP,
                          TranslationManager::recordingStop(), m_recordingStopHotkeyEdit);
    addRecordingHotkeyRow(HotkeyManager::HOTKEY_RECORDING_CANCEL,
                          TranslationManager::recordingCancel(), m_recordingCancelHotkeyEdit);
    gl->addWidget(recordingGroup);

    QGroupBox *overlayGroup = new QGroupBox(TranslationManager::tr("overlayShortcutsGroup"));
    QGridLayout *overlayLayout = new QGridLayout(overlayGroup);
    overlayLayout->setContentsMargins(10, 10, 10, 10);
    overlayLayout->setHorizontalSpacing(10);
    overlayLayout->setVerticalSpacing(6);
    m_overlayHotkeyEdits.clear();
    m_overlayConflictLabels.clear();
    const auto overlayDefs = overlayShortcutDefaults();
    for (int i = 0; i < overlayDefs.size(); ++i) {
        const int row = i / 2;
        const int col = (i % 2) * 2;
        QLabel *label = new QLabel(overlayDefs[i].label, overlayGroup);
        ThemeColors::setStyleSheet(label, QStringLiteral("color: @secondary; font-size: 12px;"));
        auto *edit = makeRecordingHotkeyEdit();
        edit->setMinimumHeight(28);
        edit->setToolTip(TranslationManager::tr("tipOverlayShortcut"));
        m_overlayHotkeyEdits.insert(overlayDefs[i].key, edit);
        auto *warning = makeConflictLabel();
        m_overlayConflictLabels.insert(overlayDefs[i].key, warning);
        connect(edit, &QKeySequenceEdit::keySequenceChanged,
                this, [this]() { updateHotkeyConflictUi(); });
        overlayLayout->addWidget(label, row, col);
        overlayLayout->addWidget(withConflictLabel(edit, warning), row, col + 1);
    }
    gl->addWidget(overlayGroup);

    QLabel *noteLabel = new QLabel(TranslationManager::hotkeyNote());
    noteLabel->setWordWrap(true);
    ThemeColors::setStyleSheet(noteLabel, "color: @hint; font-size: 12px;");
    gl->addWidget(noteLabel);

    layout->addWidget(group);
    layout->addStretch();
    scroll->setWidget(content);
    outerLayout->addWidget(scroll);
    return tab;
}

QString SettingsDialog::tessdataTargetDir() const
{
    QString dir = OcrEngine::tessdataDir();
    if (dir.trimmed().isEmpty())
        dir = QDir(ComponentPaths::componentInstallDirectory()).filePath(QStringLiteral("tesseract/tessdata"));
    return dir;
}

static bool canManageOcrLanguages(const QString &dir)
{
    QFileInfo info(dir);
    while (!info.exists()) {
        const QString parent = info.absolutePath();
        if (info.absoluteFilePath() == parent || info.isSymLink())
            return false;
        info.setFile(parent);
    }
#ifdef Q_OS_UNIX
    if (!info.isExecutable())
        return false;
#endif
    return info.isDir() && info.isWritable();
}

bool SettingsDialog::packageOperationActive() const
{
    // Also cover transitions between release lookup, download and extraction.
    return m_packageReply || m_packageExtractProcess || !m_packageOperationStatus.isEmpty()
        || !m_activeOcrDownload.isEmpty();
}

void SettingsDialog::finishPackageOperation()
{
    m_packageOperationStatus.clear();
    m_activeOcrDownload.clear();
    refreshPackageStatus();
    if (!m_pendingOcrDownloads.isEmpty())
        QTimer::singleShot(0, this, &SettingsDialog::processOcrQueue);
}

void SettingsDialog::refreshPackageStatus()
{
    if (!m_packageList)
        return;

    const bool busy = packageOperationActive() || !m_pendingOcrDownloads.isEmpty();
    const bool tesseractInstalled = QFileInfo::exists(OcrEngine::tesseractPath());
    const bool tesseractBundled = !bundledTesseractDir().isEmpty();
    const bool ffmpegBundled = !bundledFfmpegDir().isEmpty();
    const bool ffmpegInstalled = ffmpegBundled || !QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty();
#ifdef Q_OS_WIN
    const bool canDownloadComponents = true;
#else
    const bool canDownloadComponents = false;
#endif
    auto setComponentStatus = [](QLabel *label, QPushButton *button, bool installed, bool canUse, bool downloadWhenMissing = false) {
        if (label) {
            label->setText(installed ? TranslationManager::tr("packageInstalled") : TranslationManager::tr("packageMissing"));
            ThemeColors::setStyleSheet(label, installed ? "color: @successSoft;" : "color: @caution;");
        }
        if (button) {
            button->setText(installed ? TranslationManager::tr("packageDelete") : TranslationManager::tr("packageDownload"));
            button->setIcon(installed ? QIcon::fromTheme(QStringLiteral("edit-delete")) : QIcon());
            ThemeColors::setStyleSheet(button, installed ? "color: @danger;" : QString());
            button->setEnabled(canUse || (!installed && downloadWhenMissing));
        }
    };
    setComponentStatus(m_tesseractStatusLabel, m_tesseractDeleteButton, tesseractInstalled, !busy && tesseractBundled, !busy && canDownloadComponents);
    setComponentStatus(m_ffmpegStatusLabel, m_ffmpegDeleteButton, ffmpegInstalled, ffmpegBundled && !busy, !busy && canDownloadComponents);

    m_packageList->clear();
    m_packageList->setEnabled(tesseractInstalled);

    const QString tessDir = tessdataTargetDir();
    const bool writable = canManageOcrLanguages(tessDir);
    const bool canEdit = tesseractInstalled && writable && !busy;
    for (const OcrPackageDef &def : ocrPackageDefs()) {
        const QString code = QString::fromLatin1(def.code);
        const QString name = QString::fromLatin1(def.name);
        const bool installed = QFileInfo::exists(QDir(tessDir).filePath(code + QStringLiteral(".traineddata")));
        const bool active = code == m_activeOcrDownload;

        QListWidgetItem *item = new QListWidgetItem(m_packageList);
        item->setFlags(item->flags() & ~Qt::ItemIsSelectable);
        item->setData(Qt::UserRole, code);
        item->setData(Qt::UserRole + 1, installed);
        item->setSizeHint(QSize(0, 44));

        QWidget *row = new QWidget(m_packageList);
        row->setEnabled(tesseractInstalled);
        QHBoxLayout *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(6, 4, 6, 4);
        rowLayout->setSpacing(6);

        QCheckBox *selectBox = new QCheckBox(row);
        selectBox->setFixedWidth(22);
        selectBox->setEnabled(canEdit && installed);
        connect(selectBox, &QCheckBox::toggled, this, [item](bool checked) {
            item->setData(Qt::UserRole + 2, checked);
        });
        QLabel *nameLabel = new QLabel(QStringLiteral("%1 (%2)").arg(name, code), row);
        nameLabel->setFixedWidth(150);
        nameLabel->setToolTip(QStringLiteral("%1 (%2)").arg(name, code));
        QLabel *statusLabel = new QLabel(active ? TranslationManager::tr("packageDownloading") : packageStatusText(installed), row);
        ThemeColors::setStyleSheet(statusLabel, installed ? "color: @successSoft;" : "color: @caution;");
        statusLabel->setFixedWidth(128);

        QPushButton *downloadButton = new QPushButton(TranslationManager::tr("packageDownload"), row);
        QPushButton *deleteButton = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-delete")), TranslationManager::tr("packageDelete"), row);
        downloadButton->setFixedWidth(78);
        deleteButton->setFixedWidth(78);
        ThemeColors::setStyleSheet(deleteButton, "color: @danger;");
        downloadButton->setEnabled(canEdit && !installed);
        deleteButton->setEnabled(canEdit && installed);
        downloadButton->setVisible(!installed);
        connect(downloadButton, &QPushButton::clicked, this, [this, code]() { downloadOcrLanguage(code); });
        connect(deleteButton, &QPushButton::clicked, this, [this, code]() { deleteOcrLanguage(code); });

        rowLayout->addWidget(selectBox);
        rowLayout->addWidget(nameLabel);
        rowLayout->addWidget(statusLabel);
        rowLayout->addWidget(downloadButton);
        rowLayout->addWidget(deleteButton);
        m_packageList->addItem(item);
        m_packageList->setItemWidget(item, row);
    }

    if (m_packageStatusLabel) {
        m_packageStatusLabel->setText(!m_packageOperationStatus.isEmpty()
            ? m_packageOperationStatus
            : !tesseractInstalled ? TranslationManager::tr("ocrEngineMissingHint")
            : writable ? TranslationManager::tr("ocrPackageInstallHint")
                       : TranslationManager::tr("ocrLanguageReadOnly"));
    }
    if (m_essentialOcrButton) m_essentialOcrButton->setEnabled(canEdit);
    if (m_deleteSelectedOcrButton) m_deleteSelectedOcrButton->setEnabled(canEdit);
}

void SettingsDialog::downloadOcrLanguage(const QString &code)
{
    if (code.isEmpty() || code == m_activeOcrDownload || m_pendingOcrDownloads.contains(code))
        return;
    m_pendingOcrDownloads.append(code);
    processOcrQueue();
}

void SettingsDialog::processOcrQueue()
{
    if (packageOperationActive() || m_pendingOcrDownloads.isEmpty())
        return;

    const QString code = m_pendingOcrDownloads.takeFirst();
    const QString targetDir = tessdataTargetDir();
    const QString targetPath = QDir(targetDir).filePath(code + QStringLiteral(".traineddata"));
    if (QFileInfo::exists(targetPath)) {
        finishPackageOperation();
        return;
    }

    const bool writable = canManageOcrLanguages(targetDir);
    if (!writable || !QDir().mkpath(targetDir)) {
        m_pendingOcrDownloads.clear();
        QMessageBox::warning(this, TranslationManager::errTitle(),
                             TranslationManager::tr(writable ? "packageFolderCreateFailed" : "ocrLanguageReadOnly"));
        finishPackageOperation();
        return;
    }

    // Only languages with a pinned SHA-256 are offered; fail closed otherwise.
    const QString expectedSha256 = pinnedTessdataSha256(code);
    const QString sourceUrl = packageSourceUrl(code);
    if (expectedSha256.isEmpty() || sourceUrl.isEmpty()) {
        QMessageBox::warning(this, TranslationManager::errTitle(),
                             TranslationManager::tr("packageChecksumUnavailable"));
        finishPackageOperation();
        return;
    }

    m_activeOcrDownload = code;
    refreshPackageStatus();

    QNetworkRequest request{QUrl(sourceUrl)};
    request.setRawHeader("User-Agent", "EShot-Package-Manager");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(60000);
    m_packageReply = m_packageNetwork->get(request);
    connect(m_packageReply, &QNetworkReply::finished, this, [this, code, targetPath, expectedSha256]() {
        QNetworkReply *reply = m_packageReply;
        m_packageReply = nullptr;

        const bool networkOk = reply && reply->error() == QNetworkReply::NoError;
        const QByteArray data = networkOk ? reply->readAll() : QByteArray();
        const QString errorText = reply ? reply->errorString() : TranslationManager::tr("unknownNetworkError");
        if (reply)
            reply->deleteLater();

        if (!networkOk || data.size() < 1024) {
            QMessageBox::warning(this, TranslationManager::errTitle(),
                                 TranslationManager::tr("ocrPackageDownloadFailed") + errorText);
        } else if (!dataMatchesSha256(data, expectedSha256)) {
            QMessageBox::warning(this, TranslationManager::errTitle(),
                                 TranslationManager::tr("packageChecksumMismatch"));
        } else {
            QSaveFile file(targetPath);
            if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
                QMessageBox::warning(this, TranslationManager::errTitle(),
                                     TranslationManager::tr("ocrPackageWriteFailed"));
            }
        }
        finishPackageOperation();
    });
}

void SettingsDialog::deleteOcrLanguage(const QString &code)
{
    if (code.isEmpty() || packageOperationActive() || !m_pendingOcrDownloads.isEmpty()
        || !canManageOcrLanguages(tessdataTargetDir()))
        return;
    const QString path = QDir(tessdataTargetDir()).filePath(code + QStringLiteral(".traineddata"));
    if (!QFileInfo::exists(path)) {
        refreshPackageStatus();
        return;
    }
    if (!QFile::remove(path)) {
        QMessageBox::warning(this, TranslationManager::errTitle(),
                             TranslationManager::tr("ocrPackageDeleteFailed"));
    }
    refreshPackageStatus();
}

void SettingsDialog::onTesseractComponentAction()
{
    if (packageOperationActive() || !m_pendingOcrDownloads.isEmpty())
        return;
    const QString dirPath = bundledTesseractDir();
    if (dirPath.isEmpty()) {
        downloadTesseractComponent();
        return;
    }
    if (QMessageBox::question(this,
            TranslationManager::tr("deleteOcrComponentTitle"),
            TranslationManager::tr("deleteOcrComponentConfirm"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    if (!QDir(dirPath).removeRecursively()) {
        QMessageBox::warning(this, TranslationManager::errTitle(),
                             TranslationManager::tr("ocrComponentDeleteFailed"));
    }
    refreshPackageStatus();
}

void SettingsDialog::downloadTesseractComponent()
{
    downloadReleaseComponent(QStringLiteral("tesseract"), componentExeName(QStringLiteral("tesseract")), TranslationManager::tr("ocrComponentName"));
}

void SettingsDialog::downloadFfmpegComponent()
{
    downloadReleaseComponent(QStringLiteral("ffmpeg"), componentExeName(QStringLiteral("ffmpeg")), QStringLiteral("FFmpeg"));
}

void SettingsDialog::downloadReleaseComponent(const QString &componentDir, const QString &exeName, const QString &statusPrefix)
{
#ifndef Q_OS_WIN
    Q_UNUSED(componentDir);
    Q_UNUSED(exeName);
    Q_UNUSED(statusPrefix);
    QMessageBox::information(this, TranslationManager::errTitle(),
                             TranslationManager::tr("linuxComponentsViaPackageManager"));
    return;
#endif
    if (packageOperationActive() || !m_pendingOcrDownloads.isEmpty())
        return;
    m_packageOperationStatus = QStringLiteral("%1: %2").arg(
        statusPrefix,
        TranslationManager::tr("releasePackageSearching"));
    refreshPackageStatus();

    QUrl url(QStringLiteral("https://api.github.com/repos/Benoks/EShot/releases/latest"));
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "EShot-Package-Manager");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(30000);
    m_packageReply = m_packageNetwork->get(request);
    connect(m_packageReply, &QNetworkReply::finished, this, [this, componentDir, exeName, statusPrefix]() {
        QNetworkReply *reply = m_packageReply;
        m_packageReply = nullptr;
        const bool ok = reply && reply->error() == QNetworkReply::NoError;
        const QByteArray data = ok ? reply->readAll() : QByteArray();
        const QString errorText = reply ? reply->errorString() : TranslationManager::tr("unknownNetworkError");
        if (reply)
            reply->deleteLater();

        if (!ok) {
            QMessageBox::warning(this, TranslationManager::errTitle(),
                                 TranslationManager::tr("releaseInfoFailed") + errorText);
            finishPackageOperation();
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(data);
        const QJsonArray assets = doc.object().value(QStringLiteral("assets")).toArray();
        const UpdateAsset asset = selectPortableComponentAsset(assets, QSysInfo::currentCpuArchitecture());

        if (!asset.isValid()) {
            QMessageBox::warning(this, TranslationManager::errTitle(),
                                 TranslationManager::tr("portableReleaseNotFound"));
            finishPackageOperation();
            return;
        }
        // The ZIP's executables are run after install, so never accept an
        // asset without GitHub's SHA-256 digest.
        if (asset.sha256.isEmpty()) {
            QMessageBox::warning(this, TranslationManager::errTitle(),
                                 TranslationManager::tr("packageChecksumUnavailable"));
            finishPackageOperation();
            return;
        }
        downloadComponentArchive(asset.url, asset.name, asset.size, asset.sha256, componentDir, exeName, statusPrefix);
    });
}

void SettingsDialog::downloadComponentArchive(const QString &url, const QString &assetName, qint64 expectedSize,
                                              const QString &expectedSha256, const QString &componentDir,
                                              const QString &exeName, const QString &statusPrefix)
{
    QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (cacheDir.trimmed().isEmpty())
        cacheDir = QDir::tempPath() + QStringLiteral("/EShot");
    cacheDir = QDir(cacheDir).filePath(QStringLiteral("packages"));
    QDir().mkpath(cacheDir);

    m_packageDownloadPath = QDir(cacheDir).filePath(assetName.isEmpty() ? QStringLiteral("EShot_portable.zip") : assetName);
    m_packageExpectedSize = expectedSize;
    delete m_packageDownloadFile;
    m_packageDownloadFile = new QFile(m_packageDownloadPath);
    if (!m_packageDownloadFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, TranslationManager::errTitle(),
                             TranslationManager::tr("componentDownloadFileOpenFailed"));
        delete m_packageDownloadFile;
        m_packageDownloadFile = nullptr;
        finishPackageOperation();
        return;
    }

    m_packageOperationStatus = QStringLiteral("%1: %2").arg(statusPrefix, TranslationManager::tr("statusDownloading"));
    refreshPackageStatus();

    QNetworkRequest request{QUrl(url)};
    request.setRawHeader("User-Agent", "EShot-Package-Manager");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(600000);
    m_packageReply = m_packageNetwork->get(request);
    connect(m_packageReply, &QNetworkReply::readyRead, this, [this]() {
        if (m_packageDownloadFile && m_packageReply)
            m_packageDownloadFile->write(m_packageReply->readAll());
    });
    connect(m_packageReply, &QNetworkReply::finished, this, [this, expectedSha256, componentDir, exeName, statusPrefix]() {
        QNetworkReply *reply = m_packageReply;
        m_packageReply = nullptr;
        if (m_packageDownloadFile && reply)
            m_packageDownloadFile->write(reply->readAll());
        if (m_packageDownloadFile) {
            m_packageDownloadFile->flush();
            m_packageDownloadFile->close();
            delete m_packageDownloadFile;
            m_packageDownloadFile = nullptr;
        }

        const bool ok = reply && reply->error() == QNetworkReply::NoError;
        const QString errorText = reply ? reply->errorString() : TranslationManager::tr("unknownNetworkError");
        if (reply)
            reply->deleteLater();

        const qint64 size = QFileInfo(m_packageDownloadPath).size();
        if (!ok || size <= 0 || (m_packageExpectedSize > 0 && size != m_packageExpectedSize)) {
            QFile::remove(m_packageDownloadPath);
            QMessageBox::warning(this, TranslationManager::errTitle(),
                                 TranslationManager::tr("componentDownloadFailed") + errorText);
            finishPackageOperation();
            return;
        }
        // Same rule as the app updater: the archive must match the release
        // asset digest before anything from it is unpacked or executed.
        const bool digestRequired = true;
        if (!downloadedAssetDigestIsValid(m_packageDownloadPath, expectedSha256, digestRequired)) {
            QFile::remove(m_packageDownloadPath);
            QMessageBox::warning(this, TranslationManager::errTitle(),
                                 TranslationManager::tr("packageChecksumMismatch"));
            finishPackageOperation();
            return;
        }
        extractComponentArchive(m_packageDownloadPath, componentDir, exeName, statusPrefix);
    });
}

void SettingsDialog::extractComponentArchive(const QString &archivePath, const QString &componentDir,
                                             const QString &exeName, const QString &statusPrefix)
{
#ifndef Q_OS_WIN
    Q_UNUSED(archivePath);
    Q_UNUSED(componentDir);
    Q_UNUSED(exeName);
    Q_UNUSED(statusPrefix);
    finishPackageOperation();
    return;
#endif
    if (m_packageExtractProcess)
        return;
    m_packageOperationStatus = QStringLiteral("%1: %2").arg(statusPrefix, TranslationManager::tr("statusInstalling"));
    refreshPackageStatus();

    // An all-users install lives in Program Files, which a standard user
    // cannot write; fall back to the per-user components folder then.
    const QString appDir = ComponentPaths::componentInstallDirectory();
    QDir().mkpath(appDir);
    const QString extractDir = QFileInfo(archivePath).absoluteDir().filePath(QStringLiteral("extract_tesseract"));
    QString script = QStringLiteral(
        "$ErrorActionPreference='Stop';"
        "$zip=%1;$extract=%2;$app=%3;$exeName=%4;$component=%5;"
        "Remove-Item -LiteralPath $extract -Recurse -Force -ErrorAction SilentlyContinue;"
        "Expand-Archive -LiteralPath $zip -DestinationPath $extract -Force;"
        "$exe=Get-ChildItem -LiteralPath $extract -Recurse -Filter $exeName | Select-Object -First 1;"
        "if (-not $exe) { exit 2 };"
        "$src=Split-Path -Parent $exe.FullName;"
        "$dst=Join-Path $app $component;"
        "Remove-Item -LiteralPath $dst -Recurse -Force -ErrorAction SilentlyContinue;"
        "Copy-Item -LiteralPath $src -Destination $dst -Recurse -Force;"
        "Remove-Item -LiteralPath $zip -Force -ErrorAction SilentlyContinue;"
        "Remove-Item -LiteralPath $extract -Recurse -Force -ErrorAction SilentlyContinue;")
        .arg(psQuote(QDir::toNativeSeparators(archivePath)),
             psQuote(QDir::toNativeSeparators(extractDir)),
             psQuote(QDir::toNativeSeparators(appDir)),
             psQuote(exeName),
             psQuote(componentDir));

    // Run the extraction asynchronously: QProcess::execute() would freeze the
    // dialog and the whole GUI thread for the duration of the unpack.
    m_packageExtractProcess = new QProcess(this);
    connect(m_packageExtractProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_packageExtractProcess)
            return;
        m_packageExtractProcess->deleteLater();
        m_packageExtractProcess = nullptr;
        QMessageBox::warning(this, TranslationManager::errTitle(),
                             TranslationManager::tr("ocrComponentInstallFailed"));
        finishPackageOperation();
    });
    connect(m_packageExtractProcess, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status) {
        if (!m_packageExtractProcess)
            return;
        m_packageExtractProcess->deleteLater();
        m_packageExtractProcess = nullptr;
        if (status == QProcess::NormalExit && exitCode != 0) {
            QMessageBox::warning(this, TranslationManager::errTitle(),
                                 TranslationManager::tr("ocrComponentInstallFailed"));
        }
        finishPackageOperation();
    });
    m_packageExtractProcess->start(QStringLiteral("powershell.exe"),
        {QStringLiteral("-NoProfile"),
         QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
         QStringLiteral("-Command"), script});
}

void SettingsDialog::onFfmpegComponentAction()
{
    if (packageOperationActive() || !m_pendingOcrDownloads.isEmpty())
        return;
    const QString dirPath = bundledFfmpegDir();
    if (dirPath.isEmpty()) {
        downloadFfmpegComponent();
        return;
    }
    if (QMessageBox::question(this,
            TranslationManager::tr("deleteFfmpegComponentTitle"),
            TranslationManager::tr("deleteFfmpegComponentConfirm"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    if (!QDir(dirPath).removeRecursively()) {
        QMessageBox::warning(this, TranslationManager::errTitle(),
                             TranslationManager::tr("ffmpegComponentDeleteFailed"));
    }
    refreshPackageStatus();
}

void SettingsDialog::onDownloadEssentialOcr()
{
    for (const OcrPackageDef &def : ocrPackageDefs()) {
        if (!def.essential)
            continue;
        const QString code = QString::fromLatin1(def.code);
        if (!QFileInfo::exists(QDir(tessdataTargetDir()).filePath(code + QStringLiteral(".traineddata")))
            && code != m_activeOcrDownload && !m_pendingOcrDownloads.contains(code)) {
            m_pendingOcrDownloads.append(code);
        }
    }
    processOcrQueue();
}

void SettingsDialog::onDeleteSelectedOcr()
{
    const QString dir = tessdataTargetDir();
    if (!m_packageList || packageOperationActive() || !m_pendingOcrDownloads.isEmpty()
        || !canManageOcrLanguages(dir))
        return;
    bool failed = false;
    for (int i = 0; i < m_packageList->count(); ++i) {
        QListWidgetItem *item = m_packageList->item(i);
        if (!item || !item->data(Qt::UserRole + 2).toBool())
            continue;
        const QString code = item->data(Qt::UserRole).toString();
        const QString path = QDir(dir).filePath(code + QStringLiteral(".traineddata"));
        if (QFileInfo::exists(path) && !QFile::remove(path))
            failed = true;
    }
    if (failed)
        QMessageBox::warning(this, TranslationManager::errTitle(), TranslationManager::tr("ocrPackageDeleteFailed"));
    refreshPackageStatus();
}

void SettingsDialog::loadSettings()
{
    m_importedAnnotationStyle.clear();
    QString defPath = ComponentPaths::defaultSaveDirectory();

    m_savePathEdit->setText(m_settings->value("savePath", defPath).toString());
    if (m_screenshotPathEdit)
        m_screenshotPathEdit->setText(ComponentPaths::outputPreference(*m_settings, ComponentPaths::Output::Screenshot));
    if (m_gifPathEdit)
        m_gifPathEdit->setText(ComponentPaths::outputPreference(*m_settings, ComponentPaths::Output::Gif));
    if (m_videoPathEdit)
        m_videoPathEdit->setText(ComponentPaths::outputPreference(*m_settings, ComponentPaths::Output::Video));
    m_filenamePatternEdit->setText(m_settings->value("filenamePattern", "Screenshot_%Y-%M-%D_%h-%m-%s").toString());
    onFilenamePatternChanged(m_filenamePatternEdit->text());

    m_loadedRunElevated = m_runElevatedCheck && m_settings->value("runElevated", false).toBool();
    if (m_runElevatedCheck)
        m_runElevatedCheck->setChecked(m_loadedRunElevated);
    // Reflect the actual autostart entry for this executable instead of a
    // stale QSettings flag or an entry left by another EShot copy. In the
    // elevated mode the scheduled task starts EShot at logon instead.
    m_autoStartCheck->setChecked(m_loadedRunElevated
        ? m_settings->value("runElevatedAtLogon", true).toBool()
        : isAutoStartEnabled());
    m_loadedAutoStart = m_autoStartCheck->isChecked();
#ifdef Q_OS_WIN
    // The legacy-task lookup runs in the background; reflect its answer once
    // it arrives unless the user already changed the box.
    if (!m_loadedRunElevated && !m_loadedAutoStart && s_legacyAutoStartTask < 0) {
        prefetchLegacyAutoStartTask();
        auto *poll = new QTimer(this);
        poll->setInterval(200);
        connect(poll, &QTimer::timeout, this, [this, poll]() {
            if (s_legacyAutoStartTask < 0 && s_legacyAutoStartQuery)
                return;
            poll->deleteLater();
            if (s_legacyAutoStartTask == 1 && !m_autoStartCheck->isChecked()
                && m_loadedAutoStart == false) {
                m_autoStartCheck->setChecked(true);
                m_loadedAutoStart = true;
            }
        });
        poll->start();
    }
#endif
    m_showNotificationsCheck->setChecked(m_settings->value("showNotifications", true).toBool());
    if (m_notifyCopyCheck) m_notifyCopyCheck->setChecked(m_settings->value("notifyCopy", false).toBool());
    if (m_notifySaveCheck) m_notifySaveCheck->setChecked(m_settings->value("notifySave", true).toBool());
    if (m_notifyGifCheck) m_notifyGifCheck->setChecked(m_settings->value("notifyGif", true).toBool());
    if (m_notifyVideoCheck) m_notifyVideoCheck->setChecked(m_settings->value("notifyVideo", true).toBool());
    if (m_notificationOpenFolderCheck) m_notificationOpenFolderCheck->setChecked(
        m_settings->value("notificationOpenFolder", true).toBool());
    if (m_notificationOptionsWidget) m_notificationOptionsWidget->setEnabled(m_showNotificationsCheck->isChecked());
    m_playSoundCheck->setChecked(m_settings->value("playSound", false).toBool());
    m_copyPathAfterSaveCheck->setChecked(m_settings->value("copyPathAfterSave", false).toBool());
    m_rememberSettingsWindowSizeEnabled = m_settings->value(
        "rememberSettingsWindowSize", false).toBool();
    if (m_rememberSettingsWindowSizeCheck)
        m_rememberSettingsWindowSizeCheck->setChecked(m_rememberSettingsWindowSizeEnabled);

    // Language (saved as int, convert to string)
    int langInt = m_settings->value("language",
                                    static_cast<int>(TranslationManager::currentLanguage())).toInt();
    static const char* langCodes[] = {"tr","en","de","fr","es","ja","zh","ru"};
    QString lang = (langInt >= 0 && langInt <= 7) ? langCodes[langInt] : "en";
    int li = m_langCombo->findData(lang);
    if (li >= 0) m_langCombo->setCurrentIndex(li);

    QString fmt = m_settings->value("imageFormat", "PNG").toString();
    int fi = m_formatCombo->findData(fmt);
    if (fi >= 0) m_formatCombo->setCurrentIndex(fi);

    int q = m_settings->value("imageQuality", 95).toInt();
    m_qualitySlider->setValue(q);
    m_qualitySpin->setValue(q);
    m_delaySpin->setValue(m_settings->value("captureDelay", 0).toInt());
    m_closeAfterCopyCheck->setChecked(m_settings->value("closeAfterCopy", true).toBool());
    if (m_instantCopyAfterSelectionCheck)
        m_instantCopyAfterSelectionCheck->setChecked(m_settings->value("instantCopyAfterSelection", false).toBool());
    if (m_rememberLastAnnotationToolCheck)
        m_rememberLastAnnotationToolCheck->setChecked(m_settings->value("rememberLastAnnotationTool", false).toBool());
    if (m_autoLockSelectionCheck)
        m_autoLockSelectionCheck->setChecked(m_settings->value("autoLockSelection", false).toBool());

    // Moves untouched pre-preset defaults to Balanced (see the policy) and
    // keeps a chosen "Custom".
    m_customGif = savedCustomGif(*m_settings);
    m_customVideo = savedCustomVideo(*m_settings);
    m_gifQualityCustomChosen = loadGifQualityPreset(*m_settings) == RecordingQualityPreset::Custom;
    m_videoQualityCustomChosen = loadVideoQualityPreset(*m_settings) == RecordingQualityPreset::Custom;
    if (m_recordingFpsSpin)
        m_recordingFpsSpin->setValue(m_settings->value("recordingFps", DefaultGifFps).toInt());
    if (m_recordingMaxSecSpin)
        m_recordingMaxSecSpin->setValue(m_settings->value("recordingMaxSeconds", DefaultGifMaxSeconds).toInt());
    if (m_recordingLoopCombo) {
        const int loop = m_settings->value("recordingLoop", 0).toInt();
        int idx = m_recordingLoopCombo->findData(loop);
        if (idx < 0) idx = 0;
        m_recordingLoopCombo->setCurrentIndex(idx);
    }
    if (m_gifSizePresetCombo)
        selectGifMaxSide(m_gifSizePresetCombo, m_settings->value("recordingMaxSide", DefaultGifMaxSide).toInt());
    if (m_recordingStartDelaySpin)
        m_recordingStartDelaySpin->setValue(m_settings->value("recordingStartDelaySeconds", 0).toInt());
    if (m_recordingCopyToClipboardCheck)
        m_recordingCopyToClipboardCheck->setChecked(m_settings->value("recordingCopyToClipboard", false).toBool());
    if (m_recordingOpenFolderCheck)
        m_recordingOpenFolderCheck->setChecked(m_settings->value("notificationOpenFolder", true).toBool());
    if (m_videoFpsSpin)
        m_videoFpsSpin->setValue(m_settings->value("videoRecordingFps", DefaultVideoFps).toInt());
    if (m_videoMaxSecSpin)
        m_videoMaxSecSpin->setValue(m_settings->value("videoRecordingMaxSeconds", DefaultVideoMaxSeconds).toInt());
    if (m_videoCrfSpin)
        m_videoCrfSpin->setValue(m_settings->value("videoRecordingCrf", DefaultVideoCrf).toInt());
    if (m_videoHardwareEncodingCheck)
        m_videoHardwareEncodingCheck->setChecked(m_settings->value("videoHardwareEncoding", true).toBool());
    syncRecordingQualityPresets();
    const bool videoDesktopAudio = loadRecordingAudioEnabled(
        *m_settings, RecordingAudioSource::Desktop);
    const bool videoMicrophoneAudio = loadRecordingAudioEnabled(
        *m_settings, RecordingAudioSource::Microphone);
    if (m_videoDesktopAudioCheck)
        m_videoDesktopAudioCheck->setChecked(videoDesktopAudio);
    if (m_videoDesktopAudioDeviceCombo) {
        int idx = m_videoDesktopAudioDeviceCombo->findData(
            m_settings->value("videoDesktopAudioDevice", defaultDesktopAudioDevice()).toString());
        if (idx < 0) idx = 0;
        m_videoDesktopAudioDeviceCombo->setCurrentIndex(idx);
    }
    if (m_videoDesktopVolumeSlider)
        m_videoDesktopVolumeSlider->setValue(m_settings->value("videoDesktopAudioVolume", 80).toInt());
    if (m_videoDesktopVolumeSpin)
        m_videoDesktopVolumeSpin->setValue(m_settings->value("videoDesktopAudioVolume", 80).toInt());
    if (m_videoMicrophoneCheck)
        m_videoMicrophoneCheck->setChecked(videoMicrophoneAudio);
    if (m_videoMicrophoneVolumeSlider)
        m_videoMicrophoneVolumeSlider->setValue(m_settings->value("videoMicrophoneVolume", 80).toInt());
    if (m_videoMicrophoneVolumeSpin)
        m_videoMicrophoneVolumeSpin->setValue(m_settings->value("videoMicrophoneVolume", 80).toInt());
    if (m_videoMicrophoneDeviceCombo)
        MicrophoneSelector::select(m_videoMicrophoneDeviceCombo,
                                   m_settings->value("videoMicrophoneDevice", "default").toString());

    bool jpeg = (fmt == "JPEG");
    m_qualitySlider->setEnabled(jpeg);
    m_qualitySpin->setEnabled(jpeg);

    const QSignalBlocker darkModeBlocker(m_darkModeCheck);
    const QSignalBlocker highContrastBlocker(m_highContrastCheck);
    m_darkModeCheck->setChecked(m_settings->value("darkMode", true).toBool());
    int opacity = m_settings->value("overlayOpacity", 100).toInt();
    m_opacitySlider->setValue(opacity);
    const int trayClick = m_trayClickCombo->findData(m_settings->value("trayClickAction", "menu").toString());
    m_trayClickCombo->setCurrentIndex(qMax(0, trayClick));
    QString cross = m_settings->value("crosshairStyle", "dash").toString();
    int ci = m_crosshairStyleCombo->findData(cross);
    if (ci >= 0) m_crosshairStyleCombo->setCurrentIndex(ci);
    if (m_captureHintsCheck)
        m_captureHintsCheck->setChecked(m_settings->value("showCaptureHints", true).toBool());

    m_highContrastCheck->setChecked(m_settings->value("highContrast", false).toBool());
    if (m_blackTrayIconCheck)
        m_blackTrayIconCheck->setChecked(m_settings->value("blackTrayIcon", false).toBool());
    if (m_visualSearchProviderCombo) {
        const int index = m_visualSearchProviderCombo->findData(
            m_settings->value("visualSearchProvider", QStringLiteral("google")).toString());
        m_visualSearchProviderCombo->setCurrentIndex(index >= 0 ? index : 0);
    }

    QStringList visibleTools = m_settings->value("visibleTools", defaultAnnotationTools()).toStringList();
    QStringList visibleToolbarControls = m_settings->value("visibleToolbarControls", defaultToolbarControls()).toStringList();
    if (m_settings->contains("visibleToolbarControls") &&
        !m_settings->value("toolbarControlsMigratedVideo", false).toBool()) {
        if (!visibleToolbarControls.contains(QStringLiteral("Video")))
            visibleToolbarControls.append(QStringLiteral("Video"));
        // Migration flags are persisted in onSave so that merely opening the
        // dialog leaves no settings side effects.
    }
    if (m_settings->contains("visibleToolbarControls") &&
        !m_settings->value("toolbarControlsMigratedGoogleLens", false).toBool()) {
        if (!visibleToolbarControls.contains(QStringLiteral("GoogleLens")))
            visibleToolbarControls.append(QStringLiteral("GoogleLens"));
    }
    visibleToolbarControls = toolbarControlsWithSingleRecordButton(visibleToolbarControls);
    auto applyVisibility = [](QListWidget *list, const QStringList &visible) {
        if (!list) return;
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *item = list->item(i);
            QString key = item->data(Qt::UserRole).toString();
            if (!key.isEmpty())
                item->setCheckState(visible.contains(key) ? Qt::Checked : Qt::Unchecked);
        }
    };
    applyVisibility(m_toolVisibilityList, visibleTools);
    applyVisibility(m_toolbarControlVisibilityList, visibleToolbarControls);

    UINT savedMod  = static_cast<UINT>(m_settings->value("hotkeyModifiers", 0).toUInt());
    UINT savedVKey = static_cast<UINT>(m_settings->value("hotkeyVKey", VK_SNAPSHOT).toUInt());
    m_hotkeyEdit->setKeySequence(win32ToKeySequence(savedMod, savedVKey));
    if (m_recordingPauseHotkeyEdit) {
        const SettingsHotkeyDefinition hotkey = storedRecordingHotkey(*m_settings, RecordingHotkeyAction::Pause);
        m_recordingPauseHotkeyEdit->setKeySequence(win32ToKeySequence(hotkey.modifiers, hotkey.virtualKey));
    }
    if (m_recordingStopHotkeyEdit) {
        const SettingsHotkeyDefinition hotkey = storedRecordingHotkey(*m_settings, RecordingHotkeyAction::Stop);
        m_recordingStopHotkeyEdit->setKeySequence(win32ToKeySequence(hotkey.modifiers, hotkey.virtualKey));
    }
    if (m_recordingCancelHotkeyEdit) {
        const SettingsHotkeyDefinition hotkey = storedRecordingHotkey(*m_settings, RecordingHotkeyAction::Cancel);
        m_recordingCancelHotkeyEdit->setKeySequence(win32ToKeySequence(hotkey.modifiers, hotkey.virtualKey));
    }
    if (m_instantCaptureHotkeyEdit)
        m_instantCaptureHotkeyEdit->setKeySequence(win32ToKeySequence(
            static_cast<UINT>(m_settings->value("instantCaptureHotkeyModifiers", 0).toUInt()),
            static_cast<UINT>(m_settings->value("instantCaptureHotkeyVKey", 0).toUInt())));
    if (m_gifCaptureHotkeyEdit)
        m_gifCaptureHotkeyEdit->setKeySequence(win32ToKeySequence(
            static_cast<UINT>(m_settings->value("gifCaptureHotkeyModifiers", 0).toUInt()),
            static_cast<UINT>(m_settings->value("gifCaptureHotkeyVKey", 0).toUInt())));
    if (m_videoCaptureHotkeyEdit)
        m_videoCaptureHotkeyEdit->setKeySequence(win32ToKeySequence(
            static_cast<UINT>(m_settings->value("videoCaptureHotkeyModifiers", 0).toUInt()),
            static_cast<UINT>(m_settings->value("videoCaptureHotkeyVKey", 0).toUInt())));
    if (m_screenCaptureHotkeyEdit)
        m_screenCaptureHotkeyEdit->setKeySequence(win32ToKeySequence(
            static_cast<UINT>(m_settings->value("screenCaptureHotkeyModifiers", 0).toUInt()),
            static_cast<UINT>(m_settings->value("screenCaptureHotkeyVKey", 0).toUInt())));
    if (m_lastRegionHotkeyEdit)
        m_lastRegionHotkeyEdit->setKeySequence(win32ToKeySequence(
            static_cast<UINT>(m_settings->value("lastRegionHotkeyModifiers", 0).toUInt()),
            static_cast<UINT>(m_settings->value("lastRegionHotkeyVKey", 0).toUInt())));
    if (m_windowCaptureHotkeyEdit)
        m_windowCaptureHotkeyEdit->setKeySequence(win32ToKeySequence(
            static_cast<UINT>(m_settings->value("windowCaptureHotkeyModifiers", defaultWindowCaptureModifiers()).toUInt()),
            static_cast<UINT>(m_settings->value("windowCaptureHotkeyVKey", defaultWindowCaptureVirtualKey()).toUInt())));
    for (const auto &def : overlayShortcutDefaults()) {
        if (QKeySequenceEdit *edit = m_overlayHotkeyEdits.value(def.key, nullptr)) {
            const QKeySequence saved(m_settings->value(QStringLiteral("overlayShortcut/%1").arg(def.key),
                                                       def.defaultSequence).toString());
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
            // Keep invalid legacy sequences visible for correction instead of truncating them.
            edit->setMaximumSequenceLength(qMax(1, saved.count()));
#endif
            edit->setKeySequence(saved);
        }
    }
    m_hotkeyStatusLabel->setText(TranslationManager::hotkeyValid());
    ThemeColors::setStyleSheet(m_hotkeyStatusLabel, "color: @success; font-size: 12px;");
    updatePrintScreenConflictUi();
    updateHotkeyConflictUi();

    const QSize restoredSize = settingsDialogRestoredSize(
        m_rememberSettingsWindowSizeEnabled,
        m_settings->value("settingsWindowSize").toSize(), minimumSize(), maximumSize());
    if (restoredSize.isValid())
        resize(restoredSize);
}

void SettingsDialog::done(int result)
{
    if (result != QDialog::Accepted) {
        // Cancel/reject: revert any live theme preview back to the persisted
        // settings (theme changes are only persisted by onSave).
        applyEShotApplicationTheme(*qApp,
                                   m_settings->value("darkMode", true).toBool(),
                                   m_settings->value("highContrast", false).toBool());
    }
    // Only remember the window size when the dialog was actually accepted.
    if (result == QDialog::Accepted && m_rememberSettingsWindowSizeEnabled)
        m_settings->setValue("settingsWindowSize", size());
    QDialog::done(result);
}

void SettingsDialog::onHotkeyChanged(const QKeySequence &seq)
{
    UINT mod = 0, vk = 0;
    bool ok = keySequenceToWin32(seq, mod, vk);
    if (!ok || seq.isEmpty()) {
        m_hotkeyStatusLabel->setText(TranslationManager::hotkeyInvalid());
        ThemeColors::setStyleSheet(m_hotkeyStatusLabel, "color: @warning; font-size: 12px;");
    } else {
        m_hotkeyStatusLabel->setText(QString("OK: %1").arg(seq.toString(QKeySequence::NativeText)));
        ThemeColors::setStyleSheet(m_hotkeyStatusLabel, "color: @success; font-size: 12px;");
    }
    updatePrintScreenConflictUi();
}

void SettingsDialog::updatePrintScreenConflictUi()
{
    if (!m_hotkeyEdit || !m_printScreenConflictLabel || !m_printScreenFixButton)
        return;

    UINT mod = 0, vk = 0;
    const bool hotkeyOk = keySequenceToWin32(m_hotkeyEdit->keySequence(), mod, vk);
    const bool showWarning = hotkeyOk
        && HotkeyManager::isPlainPrintScreen(mod, vk)
        && HotkeyManager::isWindowsPrintScreenSnippingEnabled();

    m_printScreenConflictLabel->setVisible(showWarning);
    m_printScreenFixButton->setVisible(showWarning);
}

bool SettingsDialog::updateHotkeyConflictUi()
{
    QList<SettingsHotkeyEntry> entries;
    for (const GlobalHotkeyField &field : m_globalHotkeyFields) {
        UINT mod = 0, vk = 0;
        const QKeySequence seq = field.edit->keySequence();
        if (seq.isEmpty()) {
            // An empty capture field is saved as PrtSc (see onSave).
            if (field.id == HotkeyManager::HOTKEY_CAPTURE)
                vk = VK_SNAPSHOT;
        } else if (!keySequenceToWin32(seq, mod, vk)) {
            mod = 0;
            vk = 0;
        }
        entries.append(SettingsHotkeyEntry{field.id, {mod, vk}});
    }

    auto showWarning = [](QKeySequenceEdit *edit, QLabel *label, const QString &message) {
        const bool warning = !message.isEmpty();
        label->setText(message);
        label->setVisible(warning);
        if (edit->property("hotkeyConflict").toBool() != warning) {
            edit->setProperty("hotkeyConflict", warning);
            edit->style()->unpolish(edit);
            edit->style()->polish(edit);
        }
    };
    const auto conflicts = settingsHotkeyConflicts(entries);
    for (const GlobalHotkeyField &field : m_globalHotkeyFields) {
        QString message;
        if (conflicts.contains(field.id)) {
            for (const GlobalHotkeyField &other : m_globalHotkeyFields) {
                if (other.id == conflicts.value(field.id)) {
                    message = TranslationManager::hotkeyConflictWith().arg(other.name);
                    break;
                }
            }
        }
        showWarning(field.edit, field.conflictLabel, message);
    }

    // Overlay shortcuts have their own scope and match exactly one key event.
    const auto defs = overlayShortcutDefaults();
    QList<QKeySequence> shortcuts;
    for (const auto &def : defs) {
        auto *edit = m_overlayHotkeyEdits.value(def.key);
        shortcuts.append(edit ? edit->keySequence() : QKeySequence());
    }
    const auto duplicates = overlayShortcutConflicts(shortcuts);
    bool invalid = false;
    for (int i = 0; i < defs.size(); ++i) {
        const auto &key = defs[i].key;
        auto *edit = m_overlayHotkeyEdits.value(key);
        if (!edit)
            continue;
        QString message;
        if (!validOverlayShortcut(shortcuts[i])) {
            invalid = true;
            message = TranslationManager::errInvalidHotkey();
        } else if (duplicates.contains(i)) {
            message = TranslationManager::hotkeyConflictWith().arg(defs[duplicates.value(i)].label);
        }
        showWarning(edit, m_overlayConflictLabels.value(key), message);
    }
    return invalid || !conflicts.isEmpty() || !duplicates.isEmpty();
}

void SettingsDialog::onDisableWindowsPrintScreenSnipping()
{
    if (!HotkeyManager::setWindowsPrintScreenSnippingEnabled(false)) {
        QMessageBox::warning(this, printScreenConflictTitle(), TranslationManager::errTitle());
        return;
    }

    updatePrintScreenConflictUi();
    QMessageBox::information(
        this,
        printScreenConflictTitle(),
        TranslationManager::printScreenConflictDisabled());
}

void SettingsDialog::onRequestLinuxPrintScreenBinding()
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    const LinuxDesktopEnvironment desktop = LinuxDesktopIntegration::detect(
        qEnvironmentVariable("XDG_CURRENT_DESKTOP"),
        qEnvironmentVariable("XDG_SESSION_DESKTOP"));
    if (desktop == LinuxDesktopEnvironment::Gnome) {
        if (HotkeyManager::instance().requestLinuxPortalShortcutRebind())
            return;

        const QString integrated = QDir::home().filePath(
            QStringLiteral(".local/opt/EShot/EShot.AppImage"));
        const QString executable = LinuxGnomeShortcutInstaller::preferredExecutable(
            qEnvironmentVariable("APPIMAGE"), QCoreApplication::applicationFilePath(),
            QFileInfo::exists(integrated) ? integrated : QString());
        const auto installed = LinuxGnomeShortcutInstaller::installPrintScreen(
            LinuxGnomeShortcutInstaller::captureCommand(executable));
        if (installed.success) {
            QMessageBox::information(this, QStringLiteral("EShot"),
                                     TranslationManager::tr("gnomePrintScreenAssigned"));
        } else {
            QMessageBox::warning(this, QStringLiteral("EShot"),
                                 TranslationManager::tr("gnomeShortcutFailed")
                                     + installed.error);
        }
        return;
    }

    HotkeyManager::instance().requestLinuxPortalShortcutRebind();
    if (desktop == LinuxDesktopEnvironment::Kde
        && !QProcess::startDetached(QStringLiteral("kcmshell6"), {QStringLiteral("kcm_keys")})) {
        QMessageBox::warning(this, QStringLiteral("EShot"),
                             TranslationManager::tr("kdeShortcutSettingsOpenFailed"));
    }
#endif
}

void SettingsDialog::onFilenamePatternChanged(const QString &text)
{
    QString preview = resolvePatternPreview(text);
    QString ext = QStringLiteral("png");
    if (m_formatCombo) {
        ext = m_formatCombo->currentData().toString().toLower();
        if (ext == "jpeg") ext = QStringLiteral("jpg");
    }
    m_patternPreviewLabel->setText(TranslationManager::patternPreview() + ": " + preview + "." + ext);
}

void SettingsDialog::onBrowse()
{
    QString dir = QFileDialog::getExistingDirectory(this, TranslationManager::saveDir(), m_savePathEdit->text());
    if (!dir.isEmpty()) m_savePathEdit->setText(dir);
}

void SettingsDialog::onSelectAllTools()
{
    for (QListWidget *list : {m_toolVisibilityList, m_toolbarControlVisibilityList}) {
        if (!list) continue;
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *item = list->item(i);
            if (!item->data(Qt::UserRole).toString().isEmpty())
                item->setCheckState(Qt::Checked);
        }
    }
}

void SettingsDialog::onDeselectAllTools()
{
    for (QListWidget *list : {m_toolVisibilityList, m_toolbarControlVisibilityList}) {
        if (!list) continue;
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *item = list->item(i);
            if (!item->data(Qt::UserRole).toString().isEmpty())
                item->setCheckState(Qt::Unchecked);
        }
    }
}

void SettingsDialog::onSave()
{
    QString savePath = m_savePathEdit->text().trimmed();
    if (savePath.isEmpty())
        savePath = ComponentPaths::defaultSaveDirectory();
    if (!savePath.isEmpty()) {
        QDir dir(savePath);
        if (!dir.exists() && !dir.mkpath(".")) {
            QMessageBox::warning(this, TranslationManager::errTitle(), TranslationManager::errSaveDir() + savePath);
            return;
        }
    }
    auto validatedOptionalPath = [this](QLineEdit *edit) -> QString {
        if (!edit)
            return QString();
        const QString path = edit->text().trimmed();
        if (path.isEmpty())
            return QString();
        QDir dir(path);
        if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
            QMessageBox::warning(this, TranslationManager::errTitle(), TranslationManager::errSaveDir() + path);
            return QStringLiteral("__invalid__");
        }
        return path;
    };
    const QString screenshotPath = validatedOptionalPath(m_screenshotPathEdit);
    if (screenshotPath == QStringLiteral("__invalid__"))
        return;
    const QString gifPath = validatedOptionalPath(m_gifPathEdit);
    if (gifPath == QStringLiteral("__invalid__"))
        return;
    const QString videoPath = validatedOptionalPath(m_videoPathEdit);
    if (videoPath == QStringLiteral("__invalid__"))
        return;

    QKeySequence seq = m_hotkeyEdit->keySequence();
    UINT newMod = 0, newVKey = 0;
    if (!seq.isEmpty()) {
        if (!keySequenceToWin32(seq, newMod, newVKey)) {
            QMessageBox::warning(this, TranslationManager::errInvalidHotkeyTitle(), TranslationManager::errInvalidHotkey());
            return;
        }
    } else {
        newMod  = 0;
        newVKey = VK_SNAPSHOT;
    }

    // Validate every hotkey and apply autostart before touching live
    // registrations, so a refused step cannot leave keys half applied.
    UINT pauseMod = 0, pauseVKey = 0;
    UINT stopMod = 0, stopVKey = 0;
    UINT cancelMod = 0, cancelVKey = 0;
    if (!m_recordingPauseHotkeyEdit || !keySequenceToWin32(m_recordingPauseHotkeyEdit->keySequence(), pauseMod, pauseVKey) ||
        !m_recordingStopHotkeyEdit || !keySequenceToWin32(m_recordingStopHotkeyEdit->keySequence(), stopMod, stopVKey) ||
        !m_recordingCancelHotkeyEdit || !keySequenceToWin32(m_recordingCancelHotkeyEdit->keySequence(), cancelMod, cancelVKey)) {
        QMessageBox::warning(this, TranslationManager::errInvalidHotkeyTitle(), TranslationManager::errInvalidHotkey());
        return;
    }
    const bool recordingHotkeysChanged =
        settingsHotkeyChanged({pauseMod, pauseVKey}, storedRecordingHotkey(*m_settings, RecordingHotkeyAction::Pause)) ||
        settingsHotkeyChanged({stopMod, stopVKey}, storedRecordingHotkey(*m_settings, RecordingHotkeyAction::Stop)) ||
        settingsHotkeyChanged({cancelMod, cancelVKey}, storedRecordingHotkey(*m_settings, RecordingHotkeyAction::Cancel));
    auto optionalHotkey = [](QKeySequenceEdit *edit, UINT &mod, UINT &vkey) {
        mod = 0;
        vkey = 0;
        if (!edit || edit->keySequence().isEmpty())
            return true;
        return keySequenceToWin32(edit->keySequence(), mod, vkey);
    };
    UINT instantMod = 0, instantVKey = 0;
    UINT gifMod = 0, gifVKey = 0;
    UINT videoMod = 0, videoVKey = 0;
    UINT windowMod = 0, windowVKey = 0;
    UINT screenMod = 0, screenVKey = 0;
    UINT lastRegionMod = 0, lastRegionVKey = 0;
    if (!optionalHotkey(m_screenCaptureHotkeyEdit, screenMod, screenVKey) ||
        !optionalHotkey(m_lastRegionHotkeyEdit, lastRegionMod, lastRegionVKey) ||
        !optionalHotkey(m_instantCaptureHotkeyEdit, instantMod, instantVKey) ||
        !optionalHotkey(m_gifCaptureHotkeyEdit, gifMod, gifVKey) ||
        !optionalHotkey(m_videoCaptureHotkeyEdit, videoMod, videoVKey) ||
        !optionalHotkey(m_windowCaptureHotkeyEdit, windowMod, windowVKey)) {
        QMessageBox::warning(this, TranslationManager::errInvalidHotkeyTitle(), TranslationManager::errInvalidHotkey());
        return;
    }
    for (auto *edit : std::as_const(m_overlayHotkeyEdits)) {
        if (!validOverlayShortcut(edit->keySequence())) {
            QMessageBox::warning(this, TranslationManager::errInvalidHotkeyTitle(), TranslationManager::errInvalidHotkey());
            return;
        }
    }
    // Two EShot actions on one key would fail (Windows) or silently drop one
    // grab (X11); the fields already show which ones collide.
    if (updateHotkeyConflictUi()) {
        QMessageBox::warning(this, TranslationManager::errInvalidHotkeyTitle(),
                             TranslationManager::hotkeyConflictSave());
        return;
    }
    const bool actionHotkeysChanged =
        settingsHotkeyChanged({instantMod, instantVKey},
                              {static_cast<quint32>(m_settings->value("instantCaptureHotkeyModifiers", 0).toUInt()),
                               static_cast<quint32>(m_settings->value("instantCaptureHotkeyVKey", 0).toUInt())}) ||
        settingsHotkeyChanged({gifMod, gifVKey},
                              {static_cast<quint32>(m_settings->value("gifCaptureHotkeyModifiers", 0).toUInt()),
                               static_cast<quint32>(m_settings->value("gifCaptureHotkeyVKey", 0).toUInt())}) ||
        settingsHotkeyChanged({videoMod, videoVKey},
                              {static_cast<quint32>(m_settings->value("videoCaptureHotkeyModifiers", 0).toUInt()),
                               static_cast<quint32>(m_settings->value("videoCaptureHotkeyVKey", 0).toUInt())}) ||
        settingsHotkeyChanged({windowMod, windowVKey},
                              {static_cast<quint32>(m_settings->value("windowCaptureHotkeyModifiers", defaultWindowCaptureModifiers()).toUInt()),
                               static_cast<quint32>(m_settings->value("windowCaptureHotkeyVKey", defaultWindowCaptureVirtualKey()).toUInt())});
    const bool screenHotkeyChanged = settingsHotkeyChanged(
        {screenMod, screenVKey},
        {static_cast<quint32>(m_settings->value("screenCaptureHotkeyModifiers", 0).toUInt()),
         static_cast<quint32>(m_settings->value("screenCaptureHotkeyVKey", 0).toUInt())});
    const bool lastRegionHotkeyChanged = settingsHotkeyChanged(
        {lastRegionMod, lastRegionVKey},
        {static_cast<quint32>(m_settings->value("lastRegionHotkeyModifiers", 0).toUInt()),
         static_cast<quint32>(m_settings->value("lastRegionHotkeyVKey", 0).toUInt())});
    // Apply startup changes before persisting anything: if they fail, no
    // partial settings are written (onSave partial success guard).
    const bool wantAutoStart = m_autoStartCheck->isChecked();
    if (m_runElevatedCheck && m_runElevatedCheck->isChecked() && !m_loadedRunElevated
        && !WindowsElevatedStartup::currentInstallIsAdminProtected()
        && QMessageBox::warning(this, TranslationManager::tr("runElevated"),
                                TranslationManager::runElevatedUnsafeConfirm(),
                                QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
               != QMessageBox::Yes) {
        m_runElevatedCheck->setChecked(false);
    }
    const bool wantElevated = m_runElevatedCheck && m_runElevatedCheck->isChecked();
    if (wantElevated != m_loadedRunElevated
        || (wantElevated && wantAutoStart != m_loadedAutoStart)) {
        // One UAC prompt to create, update or remove the elevated task.
        if (!WindowsElevatedStartup::configure(wantElevated, wantAutoStart)) {
            QMessageBox::warning(this, TranslationManager::errTitle(),
                                 TranslationManager::tr("runElevatedFailed"));
            return;
        }
    }
    // The Run key starts EShot only when the elevated task does not.
    const bool wantRunKey = wantAutoStart && !wantElevated;
    const bool hadRunKey = m_loadedAutoStart && !m_loadedRunElevated;
    if (wantRunKey != hadRunKey && !setAutoStartEnabled(wantRunKey)) {
        QMessageBox::warning(this, TranslationManager::errTitle(),
                             TranslationManager::autoStartSaveFailed());
        return;
    }
    const bool offerElevatedRestart = wantElevated && !m_loadedRunElevated
        && !WindowsElevatedStartup::isProcessElevated();
    m_loadedAutoStart = wantAutoStart;
    m_loadedRunElevated = wantElevated;
    if (m_runElevatedCheck) {
        m_settings->setValue("runElevated", wantElevated);
        m_settings->setValue("runElevatedAtLogon", wantAutoStart);
    }
    const UINT oldCaptureMod = m_settings->value("hotkeyModifiers", 0).toUInt();
    const UINT oldCaptureVKey = m_settings->value("hotkeyVKey", VK_SNAPSHOT).toUInt();
    const bool captureHotkeyChanged = settingsHotkeyChanged(
        {newMod, newVKey},
        {static_cast<quint32>(oldCaptureMod), static_cast<quint32>(oldCaptureVKey)});
    if (captureHotkeyChanged) {
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
        const LinuxDesktopEnvironment desktop = LinuxDesktopIntegration::detect(
            qEnvironmentVariable("XDG_CURRENT_DESKTOP"),
            qEnvironmentVariable("XDG_SESSION_DESKTOP"));
        if (desktop == LinuxDesktopEnvironment::Gnome
            && !HotkeyManager::instance().linuxPortalShortcutsAvailable()) {
            const QString integrated = QDir::home().filePath(
                QStringLiteral(".local/opt/EShot/EShot.AppImage"));
            const QString executable = LinuxGnomeShortcutInstaller::preferredExecutable(
                qEnvironmentVariable("APPIMAGE"), QCoreApplication::applicationFilePath(),
                QFileInfo::exists(integrated) ? integrated : QString());
            const QString binding = LinuxGnomeShortcutInstaller::acceleratorFromPortableSequence(
                seq.toString(QKeySequence::PortableText));
            const auto installed = LinuxGnomeShortcutInstaller::installCaptureShortcut(
                LinuxGnomeShortcutInstaller::captureCommand(executable), binding);
            if (!installed.success) {
                QMessageBox::warning(
                    this, TranslationManager::errInvalidHotkeyTitle(),
                    TranslationManager::tr("gnomeCaptureShortcutFailed")
                        + installed.error);
                return;
            }
        }
#endif
    }
    QList<HotkeyBinding> changes;
    if (captureHotkeyChanged)
        changes.append({HotkeyManager::HOTKEY_CAPTURE, newMod, newVKey});
    if (recordingHotkeysChanged) {
        changes.append({HotkeyManager::HOTKEY_RECORDING_PAUSE, pauseMod, pauseVKey});
        changes.append({HotkeyManager::HOTKEY_RECORDING_STOP, stopMod, stopVKey});
        changes.append({HotkeyManager::HOTKEY_RECORDING_CANCEL, cancelMod, cancelVKey});
    }
    if (actionHotkeysChanged) {
        changes.append({HotkeyManager::HOTKEY_INSTANT_CAPTURE, instantMod, instantVKey});
        changes.append({HotkeyManager::HOTKEY_GIF_CAPTURE, gifMod, gifVKey});
        changes.append({HotkeyManager::HOTKEY_VIDEO_CAPTURE, videoMod, videoVKey});
        changes.append({HotkeyManager::HOTKEY_WINDOW_CAPTURE, windowMod, windowVKey});
    }
    if (screenHotkeyChanged)
        changes.append({HotkeyManager::HOTKEY_SCREEN_CAPTURE, screenMod, screenVKey});
    if (lastRegionHotkeyChanged)
        changes.append({HotkeyManager::HOTKEY_LAST_REGION_CAPTURE, lastRegionMod, lastRegionVKey});
    const QString rejected = HotkeyManager::instance().applyHotkeyChanges(changes);
    if (!rejected.isEmpty()) {
        QMessageBox::warning(this, TranslationManager::errInvalidHotkeyTitle(),
                             rejected + QStringLiteral("\n\n") + TranslationManager::hotkeyMayBeInUse());
        return;
    }

    // Save language
    QString newLang = m_langCombo->currentData().toString();
    TranslationManager::Language lang = TranslationManager::English;
    if (newLang == "tr") lang = TranslationManager::Turkish;
    else if (newLang == "ru") lang = TranslationManager::Russian;
    else if (newLang == "de") lang = TranslationManager::German;
    else if (newLang == "fr") lang = TranslationManager::French;
    else if (newLang == "es") lang = TranslationManager::Spanish;
    else if (newLang == "ja") lang = TranslationManager::Japanese;
    else if (newLang == "zh") lang = TranslationManager::Chinese;
    TranslationManager::setLanguage(lang);

    m_settings->setValue("savePath",          savePath);
    m_settings->setValue("screenshotSavePath", screenshotPath);
    m_settings->setValue("gifSavePath",        gifPath);
    m_settings->setValue("videoSavePath",      videoPath);
    m_settings->setValue("filenamePattern",    m_filenamePatternEdit->text());
    m_settings->setValue("autoStart",          m_autoStartCheck->isChecked());
    m_settings->setValue("showNotifications",  m_showNotificationsCheck->isChecked());
    if (m_notifyCopyCheck) m_settings->setValue("notifyCopy", m_notifyCopyCheck->isChecked());
    if (m_notifySaveCheck) m_settings->setValue("notifySave", m_notifySaveCheck->isChecked());
    if (m_notifyGifCheck) m_settings->setValue("notifyGif", m_notifyGifCheck->isChecked());
    if (m_notifyVideoCheck) m_settings->setValue("notifyVideo", m_notifyVideoCheck->isChecked());
    if (m_notificationOpenFolderCheck) m_settings->setValue(
        "notificationOpenFolder", m_notificationOpenFolderCheck->isChecked());
    m_settings->setValue("playSound",          m_playSoundCheck->isChecked());
    m_settings->setValue("copyPathAfterSave",  m_copyPathAfterSaveCheck->isChecked());
    m_rememberSettingsWindowSizeEnabled = m_rememberSettingsWindowSizeCheck
        && m_rememberSettingsWindowSizeCheck->isChecked();
    m_settings->setValue("rememberSettingsWindowSize", m_rememberSettingsWindowSizeEnabled);
    for (auto it = m_importedAnnotationStyle.cbegin(); it != m_importedAnnotationStyle.cend(); ++it)
        m_settings->setValue(it.key(), it.value());
    if (m_importedUploadProvider.isValid())
        m_settings->setValue("uploadProvider", m_importedUploadProvider.toInt());
    if (m_rememberSettingsWindowSizeEnabled)
        m_settings->setValue("settingsWindowSize", size());
    else
        m_settings->remove("settingsWindowSize");

    m_settings->setValue("imageFormat",        m_formatCombo->currentData().toString());
    m_settings->setValue("imageQuality",       m_qualitySpin->value());
    m_settings->setValue("captureDelay",       m_delaySpin->value());
    m_settings->remove("copyAfterCapture"); // retired, never had an effect
    m_settings->setValue("closeAfterCopy",     m_closeAfterCopyCheck->isChecked());
    m_settings->setValue("instantCopyAfterSelection",
                         m_instantCopyAfterSelectionCheck ? m_instantCopyAfterSelectionCheck->isChecked() : false);
    m_settings->setValue("rememberLastAnnotationTool",
                         m_rememberLastAnnotationToolCheck ? m_rememberLastAnnotationToolCheck->isChecked() : false);
    m_settings->setValue("autoLockSelection",
                         m_autoLockSelectionCheck ? m_autoLockSelectionCheck->isChecked() : false);

    m_settings->setValue("darkMode",           m_darkModeCheck->isChecked());
    m_settings->setValue("overlayOpacity",     m_opacitySlider->value());
    m_settings->setValue("crosshairStyle",     m_crosshairStyleCombo->currentData().toString());
    m_settings->setValue("trayClickAction", m_trayClickCombo->currentData().toString());
    if (m_captureHintsCheck)
        m_settings->setValue("showCaptureHints", m_captureHintsCheck->isChecked());
    m_settings->setValue("highContrast",       m_highContrastCheck->isChecked());
    m_settings->setValue("blackTrayIcon",      m_blackTrayIconCheck ? m_blackTrayIconCheck->isChecked() : false);
    if (m_visualSearchProviderCombo)
        m_settings->setValue("visualSearchProvider", m_visualSearchProviderCombo->currentData().toString());

    QStringList visibleTools;
    QStringList visibleToolbarControls;
    auto collectVisible = [](QListWidget *list) {
        QStringList result;
        if (!list) return result;
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *item = list->item(i);
            QString key = item->data(Qt::UserRole).toString();
            if (!key.isEmpty() && item->checkState() == Qt::Checked)
                result.append(key);
        }
        return result;
    };
    visibleTools = collectVisible(m_toolVisibilityList);
    visibleToolbarControls = collectVisible(m_toolbarControlVisibilityList);
    m_settings->setValue("visibleTools", visibleTools);
    m_settings->setValue("visibleToolbarControls", visibleToolbarControls);
    if (!m_settings->value("toolbarControlsMigratedVideo", false).toBool())
        m_settings->setValue("toolbarControlsMigratedVideo", true);
    if (!m_settings->value("toolbarControlsMigratedGoogleLens", false).toBool())
        m_settings->setValue("toolbarControlsMigratedGoogleLens", true);

    m_settings->setValue("hotkeyModifiers", newMod);
    m_settings->setValue("hotkeyVKey",      newVKey);
    m_settings->setValue("recordingPauseHotkeyModifiers", pauseMod);
    m_settings->setValue("recordingPauseHotkeyVKey",      pauseVKey);
    m_settings->setValue("recordingStopHotkeyModifiers",  stopMod);
    m_settings->setValue("recordingStopHotkeyVKey",       stopVKey);
    m_settings->setValue("recordingCancelHotkeyModifiers", cancelMod);
    m_settings->setValue("recordingCancelHotkeyVKey",      cancelVKey);
    m_settings->setValue("instantCaptureHotkeyModifiers", instantMod);
    m_settings->setValue("instantCaptureHotkeyVKey",      instantVKey);
    m_settings->setValue("gifCaptureHotkeyModifiers",     gifMod);
    m_settings->setValue("gifCaptureHotkeyVKey",          gifVKey);
    m_settings->setValue("videoCaptureHotkeyModifiers",   videoMod);
    m_settings->setValue("videoCaptureHotkeyVKey",        videoVKey);
    m_settings->setValue("windowCaptureHotkeyModifiers", windowMod);
    m_settings->setValue("windowCaptureHotkeyVKey",      windowVKey);
    m_settings->setValue("screenCaptureHotkeyModifiers", screenMod);
    m_settings->setValue("screenCaptureHotkeyVKey",      screenVKey);
    m_settings->setValue("lastRegionHotkeyModifiers", lastRegionMod);
    m_settings->setValue("lastRegionHotkeyVKey",      lastRegionVKey);
    for (auto it = m_overlayHotkeyEdits.constBegin(); it != m_overlayHotkeyEdits.constEnd(); ++it) {
        if (it.value())
            m_settings->setValue(QStringLiteral("overlayShortcut/%1").arg(it.key()),
                                 it.value()->keySequence().toString(QKeySequence::PortableText));
    }

    if (m_recordingFpsSpin)
        m_settings->setValue("recordingFps", m_recordingFpsSpin->value());
    if (m_recordingMaxSecSpin)
        m_settings->setValue("recordingMaxSeconds", m_recordingMaxSecSpin->value());
    if (m_recordingLoopCombo)
        m_settings->setValue("recordingLoop", m_recordingLoopCombo->currentData().toInt());
    if (m_gifSizePresetCombo)
        m_settings->setValue("recordingMaxSide", m_gifSizePresetCombo->currentData().toInt());
    if (m_recordingStartDelaySpin)
        m_settings->setValue("recordingStartDelaySeconds", m_recordingStartDelaySpin->value());
    if (m_videoFpsSpin)
        m_settings->setValue("videoRecordingFps", m_videoFpsSpin->value());
    if (m_videoMaxSecSpin)
        m_settings->setValue("videoRecordingMaxSeconds", m_videoMaxSecSpin->value());
    if (m_videoCrfSpin)
        m_settings->setValue("videoRecordingCrf", m_videoCrfSpin->value());
    if (m_gifQualityPresetCombo->currentData().toInt() == int(RecordingQualityPreset::Custom))
        m_customGif = GifQualityValues{m_gifSizePresetCombo->currentData().toInt(), m_recordingFpsSpin->value()};
    if (m_videoQualityPresetCombo->currentData().toInt() == int(RecordingQualityPreset::Custom))
        m_customVideo = VideoQualityValues{m_videoCrfSpin->value(), m_videoFpsSpin->value()};
    if (m_customGif)
        rememberCustomGif(*m_settings, *m_customGif);
    if (m_customVideo)
        rememberCustomVideo(*m_settings, *m_customVideo);
    if (m_gifQualityPresetCombo)
        m_settings->setValue("gifQualityPreset", recordingQualityPresetKey(
            static_cast<RecordingQualityPreset>(m_gifQualityPresetCombo->currentData().toInt())));
    if (m_videoQualityPresetCombo)
        m_settings->setValue("videoQualityPreset", recordingQualityPresetKey(
            static_cast<RecordingQualityPreset>(m_videoQualityPresetCombo->currentData().toInt())));
    if (m_recordingCopyToClipboardCheck)
        m_settings->setValue("recordingCopyToClipboard", m_recordingCopyToClipboardCheck->isChecked());
    if (m_videoHardwareEncodingCheck)
        m_settings->setValue("videoHardwareEncoding", m_videoHardwareEncodingCheck->isChecked());
    const bool desktopAudio = m_videoDesktopAudioCheck && m_videoDesktopAudioCheck->isChecked();
    const bool microphoneAudio = m_videoMicrophoneCheck && m_videoMicrophoneCheck->isChecked();
    m_settings->setValue("videoDesktopAudioEnabled", desktopAudio);
    m_settings->setValue("videoMicrophoneEnabled", microphoneAudio);
    m_settings->setValue("videoDesktopAudioVolume", m_videoDesktopVolumeSpin ? m_videoDesktopVolumeSpin->value() : 80);
    m_settings->setValue("videoMicrophoneVolume", m_videoMicrophoneVolumeSpin ? m_videoMicrophoneVolumeSpin->value() : 80);
    m_settings->setValue("videoDesktopAudioDevice", m_videoDesktopAudioDeviceCombo
        ? m_videoDesktopAudioDeviceCombo->currentData().toString() : defaultDesktopAudioDevice());
    m_settings->setValue("videoMicrophoneDevice",
                         m_videoMicrophoneDeviceCombo ? m_videoMicrophoneDeviceCombo->currentData().toString() : QStringLiteral("default"));
    m_settings->setValue("videoAudioMode", desktopAudio && microphoneAudio ? QStringLiteral("both")
        : desktopAudio ? QStringLiteral("desktop")
        : microphoneAudio ? QStringLiteral("microphone")
        : QStringLiteral("none"));

    m_settings->sync();
    // The new elevated instance replaces this one when it starts.
    if (offerElevatedRestart
        && QMessageBox::question(this, TranslationManager::tr("runElevated"),
                                 TranslationManager::tr("runElevatedRestart"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes)
               == QMessageBox::Yes) {
        WindowsElevatedStartup::launchElevated();
    }
    accept();
}

void SettingsDialog::onReset()
{
    if (QMessageBox::question(this, TranslationManager::resetTitle(),
            TranslationManager::resetConfirm(),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        // The elevated start task lives outside QSettings; remove it too, or
        // EShot keeps starting elevated while Settings shows the option off.
        if (WindowsElevatedStartup::isSupported() && m_settings->value("runElevated", false).toBool()
            && !WindowsElevatedStartup::configure(false, false)) {
            QMessageBox::warning(this, TranslationManager::errTitle(), TranslationManager::tr("runElevatedFailed"));
            return;
        }
        const auto pause = platformDefaultRecordingHotkey(RecordingHotkeyAction::Pause);
        const auto stop = platformDefaultRecordingHotkey(RecordingHotkeyAction::Stop);
        const auto cancel = platformDefaultRecordingHotkey(RecordingHotkeyAction::Cancel);
        const QString rejected = HotkeyManager::instance().applyHotkeyChanges({
            {HotkeyManager::HOTKEY_CAPTURE, 0, VK_SNAPSHOT},
            {HotkeyManager::HOTKEY_RECORDING_PAUSE, pause.modifiers, pause.virtualKey},
            {HotkeyManager::HOTKEY_RECORDING_STOP, stop.modifiers, stop.virtualKey},
            {HotkeyManager::HOTKEY_RECORDING_CANCEL, cancel.modifiers, cancel.virtualKey},
            {HotkeyManager::HOTKEY_INSTANT_CAPTURE, 0, 0},
            {HotkeyManager::HOTKEY_GIF_CAPTURE, 0, 0},
            {HotkeyManager::HOTKEY_VIDEO_CAPTURE, 0, 0},
            {HotkeyManager::HOTKEY_WINDOW_CAPTURE, defaultWindowCaptureModifiers(), defaultWindowCaptureVirtualKey()},
            {HotkeyManager::HOTKEY_SCREEN_CAPTURE, 0, 0},
            {HotkeyManager::HOTKEY_LAST_REGION_CAPTURE, 0, 0}});
        if (!rejected.isEmpty()) {
            QMessageBox::warning(this, TranslationManager::errInvalidHotkeyTitle(),
                                 rejected + QStringLiteral("\n\n") + TranslationManager::hotkeyMayBeInUse());
            return;
        }
        // Reset the preferences, not the first-run setup state.
        QHash<QString, QVariant> keep;
        for (const QString &key : {QStringLiteral("wizardCompleted"),
                                   QStringLiteral("linuxSetupCompleted")}) {
            if (m_settings->contains(key))
                keep.insert(key, m_settings->value(key));
        }
        m_settings->clear();
        for (auto it = keep.cbegin(); it != keep.cend(); ++it)
            m_settings->setValue(it.key(), it.value());
        m_settings->sync();
        m_loadedRunElevated = false;
        TranslationManager::init();
        loadSettings();
        // loadSettings() sets the theme boxes with their signals blocked.
        onThemeChanged();
    }
}

void SettingsDialog::onExportSettings()
{
    QString path = QFileDialog::getSaveFileName(this, TranslationManager::exportSettings(),
        QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) + "/EShot_Settings.json",
        "JSON (*.json)");
    if (path.isEmpty()) return;

    QJsonObject obj;
    obj["annotationStyle"] = AnnotationPreferences::toJson(*m_settings, m_importedAnnotationStyle);
    obj["language"] = m_langCombo->currentData().toString();
    obj["savePath"] = m_savePathEdit->text();
    obj["screenshotSavePath"] = m_screenshotPathEdit ? m_screenshotPathEdit->text() : QString();
    obj["gifSavePath"] = m_gifPathEdit ? m_gifPathEdit->text() : QString();
    obj["videoSavePath"] = m_videoPathEdit ? m_videoPathEdit->text() : QString();
    obj["filenamePattern"] = m_filenamePatternEdit->text();
    obj["autoStart"] = m_autoStartCheck->isChecked();
    if (m_runElevatedCheck)
        obj["runElevated"] = m_runElevatedCheck->isChecked();
    obj["showNotifications"] = m_showNotificationsCheck->isChecked();
    obj["notifyCopy"] = m_notifyCopyCheck ? m_notifyCopyCheck->isChecked() : false;
    obj["notifySave"] = m_notifySaveCheck ? m_notifySaveCheck->isChecked() : true;
    obj["notifyGif"] = m_notifyGifCheck ? m_notifyGifCheck->isChecked() : true;
    obj["notifyVideo"] = m_notifyVideoCheck ? m_notifyVideoCheck->isChecked() : true;
    obj["notificationOpenFolder"] = m_notificationOpenFolderCheck
        ? m_notificationOpenFolderCheck->isChecked() : true;
    obj["playSound"] = m_playSoundCheck->isChecked();
    obj["copyPathAfterSave"] = m_copyPathAfterSaveCheck->isChecked();
    obj["imageFormat"] = m_formatCombo->currentData().toString();
    obj["imageQuality"] = m_qualitySpin->value();
    obj["captureDelay"] = m_delaySpin->value();
    obj["closeAfterCopy"] = m_closeAfterCopyCheck->isChecked();
    obj["instantCopyAfterSelection"] = m_instantCopyAfterSelectionCheck ? m_instantCopyAfterSelectionCheck->isChecked() : false;
    obj["rememberLastAnnotationTool"] = m_rememberLastAnnotationToolCheck ? m_rememberLastAnnotationToolCheck->isChecked() : false;
    obj["autoLockSelection"] = m_autoLockSelectionCheck ? m_autoLockSelectionCheck->isChecked() : false;
    obj["darkMode"] = m_darkModeCheck->isChecked();
    obj["overlayOpacity"] = m_opacitySlider->value();
    obj["crosshairStyle"] = m_crosshairStyleCombo->currentData().toString();
    obj["trayClickAction"] = m_trayClickCombo->currentData().toString();
    obj["showCaptureHints"] = m_captureHintsCheck ? m_captureHintsCheck->isChecked() : true;
    obj["highContrast"] = m_highContrastCheck->isChecked();
    obj["blackTrayIcon"] = m_blackTrayIconCheck ? m_blackTrayIconCheck->isChecked() : false;

    QJsonArray tools;
    QJsonArray toolbarControls;
    auto appendChecked = [](QListWidget *list, QJsonArray &array) {
        if (!list) return;
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *item = list->item(i);
            QString key = item->data(Qt::UserRole).toString();
            if (!key.isEmpty() && item->checkState() == Qt::Checked)
                array.append(key);
        }
    };
    appendChecked(m_toolVisibilityList, tools);
    appendChecked(m_toolbarControlVisibilityList, toolbarControls);
    obj["visibleTools"] = tools;
    obj["visibleToolbarControls"] = toolbarControls;

    auto appendHotkey = [&obj](const char *modKey, const char *vkeyKey, QKeySequenceEdit *edit) {
        UINT mod = 0, vk = 0;
        // An empty field goes out as 0/0, so importing it clears that hotkey
        // instead of keeping the current one (e.g. a default Shift+PrtSc).
        if (edit && (edit->keySequence().isEmpty()
                     || keySequenceToWin32(edit->keySequence(), mod, vk))) {
            obj[modKey] = static_cast<int>(mod);
            obj[vkeyKey] = static_cast<int>(vk);
        }
    };
    appendHotkey("hotkeyModifiers", "hotkeyVKey", m_hotkeyEdit);
    appendHotkey("recordingPauseHotkeyModifiers", "recordingPauseHotkeyVKey", m_recordingPauseHotkeyEdit);
    appendHotkey("recordingStopHotkeyModifiers", "recordingStopHotkeyVKey", m_recordingStopHotkeyEdit);
    appendHotkey("recordingCancelHotkeyModifiers", "recordingCancelHotkeyVKey", m_recordingCancelHotkeyEdit);
    appendHotkey("instantCaptureHotkeyModifiers", "instantCaptureHotkeyVKey", m_instantCaptureHotkeyEdit);
    appendHotkey("gifCaptureHotkeyModifiers", "gifCaptureHotkeyVKey", m_gifCaptureHotkeyEdit);
    appendHotkey("videoCaptureHotkeyModifiers", "videoCaptureHotkeyVKey", m_videoCaptureHotkeyEdit);
    appendHotkey("windowCaptureHotkeyModifiers", "windowCaptureHotkeyVKey", m_windowCaptureHotkeyEdit);
    appendHotkey("screenCaptureHotkeyModifiers", "screenCaptureHotkeyVKey", m_screenCaptureHotkeyEdit);
    appendHotkey("lastRegionHotkeyModifiers", "lastRegionHotkeyVKey", m_lastRegionHotkeyEdit);
    obj["uploadProvider"] = m_importedUploadProvider.isValid()
        ? m_importedUploadProvider.toInt()
        : m_settings->value("uploadProvider", 0).toInt();
    if (m_visualSearchProviderCombo)
        obj["visualSearchProvider"] = m_visualSearchProviderCombo->currentData().toString();
    if (m_rememberSettingsWindowSizeCheck)
        obj["rememberSettingsWindowSize"] = m_rememberSettingsWindowSizeCheck->isChecked();
    QJsonObject overlayShortcuts;
    for (auto it = m_overlayHotkeyEdits.constBegin(); it != m_overlayHotkeyEdits.constEnd(); ++it) {
        if (it.value())
            overlayShortcuts[it.key()] = it.value()->keySequence().toString(QKeySequence::PortableText);
    }
    obj["overlayShortcuts"] = overlayShortcuts;

    if (m_recordingFpsSpin)
        obj["recordingFps"] = m_recordingFpsSpin->value();
    if (m_recordingMaxSecSpin)
        obj["recordingMaxSeconds"] = m_recordingMaxSecSpin->value();
    if (m_recordingLoopCombo)
        obj["recordingLoop"] = m_recordingLoopCombo->currentData().toInt();
    if (m_gifSizePresetCombo)
        obj["recordingMaxSide"] = m_gifSizePresetCombo->currentData().toInt();
    if (m_recordingStartDelaySpin)
        obj["recordingStartDelaySeconds"] = m_recordingStartDelaySpin->value();
    if (m_videoFpsSpin)
        obj["videoRecordingFps"] = m_videoFpsSpin->value();
    if (m_videoMaxSecSpin)
        obj["videoRecordingMaxSeconds"] = m_videoMaxSecSpin->value();
    if (m_videoCrfSpin)
        obj["videoRecordingCrf"] = m_videoCrfSpin->value();
    if (m_gifQualityPresetCombo)
        obj["gifQualityPreset"] = recordingQualityPresetKey(
            static_cast<RecordingQualityPreset>(m_gifQualityPresetCombo->currentData().toInt()));
    if (m_videoQualityPresetCombo)
        obj["videoQualityPreset"] = recordingQualityPresetKey(
            static_cast<RecordingQualityPreset>(m_videoQualityPresetCombo->currentData().toInt()));
    if (m_recordingCopyToClipboardCheck)
        obj["recordingCopyToClipboard"] = m_recordingCopyToClipboardCheck->isChecked();
    if (m_videoHardwareEncodingCheck)
        obj["videoHardwareEncoding"] = m_videoHardwareEncodingCheck->isChecked();
    if (m_videoDesktopAudioDeviceCombo)
        obj["videoDesktopAudioDevice"] = m_videoDesktopAudioDeviceCombo->currentData().toString();
    const bool desktopAudio = m_videoDesktopAudioCheck && m_videoDesktopAudioCheck->isChecked();
    const bool microphoneAudio = m_videoMicrophoneCheck && m_videoMicrophoneCheck->isChecked();
    obj["videoDesktopAudioEnabled"] = desktopAudio;
    obj["videoMicrophoneEnabled"] = microphoneAudio;
    obj["videoDesktopAudioVolume"] = m_videoDesktopVolumeSpin ? m_videoDesktopVolumeSpin->value() : 80;
    obj["videoMicrophoneVolume"] = m_videoMicrophoneVolumeSpin ? m_videoMicrophoneVolumeSpin->value() : 80;
    obj["videoMicrophoneDevice"] = m_videoMicrophoneDeviceCombo ? m_videoMicrophoneDeviceCombo->currentData().toString() : QStringLiteral("default");
    obj["videoAudioMode"] = desktopAudio && microphoneAudio ? QStringLiteral("both")
        : desktopAudio ? QStringLiteral("desktop")
        : microphoneAudio ? QStringLiteral("microphone")
        : QStringLiteral("none");

    const QByteArray data = QJsonDocument(obj).toJson();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        QMessageBox::warning(this, TranslationManager::errTitle(),
                             TranslationManager::tr("errSaveFile") + QDir::toNativeSeparators(path));
        return;
    }
    QMessageBox::information(this, TranslationManager::exportSettings(), TranslationManager::exportSuccess());
}

void SettingsDialog::onImportSettings()
{
    QString path = QFileDialog::getOpenFileName(this, TranslationManager::importSettings(),
        QStandardPaths::writableLocation(QStandardPaths::DesktopLocation),
        "JSON (*.json)");
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, TranslationManager::errTitle(), TranslationManager::importError());
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (doc.isNull() || !doc.isObject()) {
        QMessageBox::warning(this, TranslationManager::errTitle(), TranslationManager::importError());
        return;
    }

    QJsonObject obj = doc.object();

    const auto shortcuts = obj.value("overlayShortcuts").toObject();
    for (auto it = shortcuts.begin(); it != shortcuts.end(); ++it) {
        if (!m_overlayHotkeyEdits.contains(it.key()))
            continue;
        const QKeySequence seq(it.value().toString());
        if (!it.value().isString() || (!it.value().toString().isEmpty() && seq.isEmpty())
            || !validOverlayShortcut(seq)) {
            QMessageBox::warning(this, TranslationManager::errInvalidHotkeyTitle(), TranslationManager::errInvalidHotkey());
            return;
        }
    }

    m_importedAnnotationStyle = AnnotationPreferences::validated(obj.value("annotationStyle").toObject());
    if (obj.contains("language")) {
        int li = m_langCombo->findData(obj["language"].toString());
        if (li >= 0) m_langCombo->setCurrentIndex(li);
    }
    if (obj.contains("savePath")) m_savePathEdit->setText(obj["savePath"].toString());
    if (m_screenshotPathEdit && obj.contains("screenshotSavePath")) m_screenshotPathEdit->setText(obj["screenshotSavePath"].toString());
    if (m_gifPathEdit && obj.contains("gifSavePath")) m_gifPathEdit->setText(obj["gifSavePath"].toString());
    if (m_videoPathEdit && obj.contains("videoSavePath")) m_videoPathEdit->setText(obj["videoSavePath"].toString());
    if (obj.contains("filenamePattern")) m_filenamePatternEdit->setText(obj["filenamePattern"].toString());
    if (obj.contains("autoStart")) m_autoStartCheck->setChecked(obj["autoStart"].toBool());
    if (obj.contains("runElevated") && m_runElevatedCheck)
        m_runElevatedCheck->setChecked(obj["runElevated"].toBool());
    if (obj.contains("showNotifications")) m_showNotificationsCheck->setChecked(obj["showNotifications"].toBool());
    if (m_notifyCopyCheck && obj.contains("notifyCopy")) m_notifyCopyCheck->setChecked(obj["notifyCopy"].toBool());
    if (m_notifySaveCheck && obj.contains("notifySave")) m_notifySaveCheck->setChecked(obj["notifySave"].toBool());
    if (m_notifyGifCheck && obj.contains("notifyGif")) m_notifyGifCheck->setChecked(obj["notifyGif"].toBool());
    if (m_notifyVideoCheck && obj.contains("notifyVideo")) m_notifyVideoCheck->setChecked(obj["notifyVideo"].toBool());
    if (m_notificationOpenFolderCheck && obj.contains("notificationOpenFolder")) {
        m_notificationOpenFolderCheck->setChecked(obj["notificationOpenFolder"].toBool());
    }
    if (m_notificationOptionsWidget) m_notificationOptionsWidget->setEnabled(m_showNotificationsCheck->isChecked());
    if (obj.contains("playSound")) m_playSoundCheck->setChecked(obj["playSound"].toBool());
    if (obj.contains("copyPathAfterSave")) m_copyPathAfterSaveCheck->setChecked(obj["copyPathAfterSave"].toBool());
    if (obj.contains("imageFormat")) {
        int fi = m_formatCombo->findData(obj["imageFormat"].toString());
        if (fi >= 0) m_formatCombo->setCurrentIndex(fi);
    }
    if (obj.contains("imageQuality")) {
        m_qualitySlider->setValue(obj["imageQuality"].toInt());
        m_qualitySpin->setValue(obj["imageQuality"].toInt());
    }
    if (obj.contains("captureDelay")) m_delaySpin->setValue(obj["captureDelay"].toInt());
    if (obj.contains("closeAfterCopy")) m_closeAfterCopyCheck->setChecked(obj["closeAfterCopy"].toBool());
    if (m_instantCopyAfterSelectionCheck && obj.contains("instantCopyAfterSelection"))
        m_instantCopyAfterSelectionCheck->setChecked(obj["instantCopyAfterSelection"].toBool());
    if (m_rememberLastAnnotationToolCheck && obj.contains("rememberLastAnnotationTool"))
        m_rememberLastAnnotationToolCheck->setChecked(obj["rememberLastAnnotationTool"].toBool());
    if (m_autoLockSelectionCheck && obj.contains("autoLockSelection"))
        m_autoLockSelectionCheck->setChecked(obj["autoLockSelection"].toBool());
    if (obj.contains("darkMode")) m_darkModeCheck->setChecked(obj["darkMode"].toBool());
    if (obj.contains("overlayOpacity")) m_opacitySlider->setValue(obj["overlayOpacity"].toInt());
    if (obj.contains("trayClickAction")) {
        const int ti = m_trayClickCombo->findData(obj["trayClickAction"].toString());
        if (ti >= 0) m_trayClickCombo->setCurrentIndex(ti);
    }
    if (obj.contains("crosshairStyle")) {
        int ci = m_crosshairStyleCombo->findData(obj["crosshairStyle"].toString());
        if (ci >= 0) m_crosshairStyleCombo->setCurrentIndex(ci);
    }
    if (obj.contains("showCaptureHints") && m_captureHintsCheck)
        m_captureHintsCheck->setChecked(obj["showCaptureHints"].toBool());
    if (obj.contains("highContrast")) m_highContrastCheck->setChecked(obj["highContrast"].toBool());
    if (obj.contains("blackTrayIcon") && m_blackTrayIconCheck)
        m_blackTrayIconCheck->setChecked(obj["blackTrayIcon"].toBool());
    if (obj.contains("visibleTools")) {
        QJsonArray tools = obj["visibleTools"].toArray();
        QStringList visibleTools;
        for (const auto &t : tools) visibleTools.append(t.toString());
        if (m_toolVisibilityList) {
            for (int i = 0; i < m_toolVisibilityList->count(); ++i) {
                QListWidgetItem *item = m_toolVisibilityList->item(i);
                item->setCheckState(visibleTools.contains(item->data(Qt::UserRole).toString()) ? Qt::Checked : Qt::Unchecked);
            }
        }
    }
    if (obj.contains("visibleToolbarControls")) {
        QJsonArray controls = obj["visibleToolbarControls"].toArray();
        QStringList visibleControls;
        for (const auto &c : controls) visibleControls.append(c.toString());
        visibleControls = toolbarControlsWithSingleRecordButton(visibleControls);
        if (m_toolbarControlVisibilityList) {
            for (int i = 0; i < m_toolbarControlVisibilityList->count(); ++i) {
                QListWidgetItem *item = m_toolbarControlVisibilityList->item(i);
                item->setCheckState(visibleControls.contains(item->data(Qt::UserRole).toString()) ? Qt::Checked : Qt::Unchecked);
            }
        }
    }
    if (obj.contains("hotkeyModifiers") && obj.contains("hotkeyVKey")) {
        m_hotkeyEdit->setKeySequence(win32ToKeySequence(
            static_cast<UINT>(obj["hotkeyModifiers"].toInt()),
            static_cast<UINT>(obj["hotkeyVKey"].toInt())));
    }
    auto importHotkey = [&obj](const char *modKey, const char *vkeyKey, QKeySequenceEdit *edit) {
        if (edit && obj.contains(modKey) && obj.contains(vkeyKey)) {
            edit->setKeySequence(win32ToKeySequence(
                static_cast<UINT>(obj[modKey].toInt()),
                static_cast<UINT>(obj[vkeyKey].toInt())));
        }
    };
    importHotkey("recordingPauseHotkeyModifiers", "recordingPauseHotkeyVKey", m_recordingPauseHotkeyEdit);
    importHotkey("recordingStopHotkeyModifiers", "recordingStopHotkeyVKey", m_recordingStopHotkeyEdit);
    importHotkey("recordingCancelHotkeyModifiers", "recordingCancelHotkeyVKey", m_recordingCancelHotkeyEdit);
    importHotkey("instantCaptureHotkeyModifiers", "instantCaptureHotkeyVKey", m_instantCaptureHotkeyEdit);
    importHotkey("gifCaptureHotkeyModifiers", "gifCaptureHotkeyVKey", m_gifCaptureHotkeyEdit);
    importHotkey("videoCaptureHotkeyModifiers", "videoCaptureHotkeyVKey", m_videoCaptureHotkeyEdit);
    importHotkey("windowCaptureHotkeyModifiers", "windowCaptureHotkeyVKey", m_windowCaptureHotkeyEdit);
    importHotkey("screenCaptureHotkeyModifiers", "screenCaptureHotkeyVKey", m_screenCaptureHotkeyEdit);
    importHotkey("lastRegionHotkeyModifiers", "lastRegionHotkeyVKey", m_lastRegionHotkeyEdit);
    if (obj.contains("uploadProvider"))
        m_importedUploadProvider = obj["uploadProvider"].toInt(-1);
    if (obj.contains("visualSearchProvider") && m_visualSearchProviderCombo) {
        const int index = m_visualSearchProviderCombo->findData(obj["visualSearchProvider"].toString());
        if (index >= 0) m_visualSearchProviderCombo->setCurrentIndex(index);
    }
    if (obj.contains("rememberSettingsWindowSize") && m_rememberSettingsWindowSizeCheck)
        m_rememberSettingsWindowSizeCheck->setChecked(obj["rememberSettingsWindowSize"].toBool());
    if (!shortcuts.isEmpty()) {
        for (auto it = m_overlayHotkeyEdits.begin(); it != m_overlayHotkeyEdits.end(); ++it) {
            if (it.value() && shortcuts.contains(it.key()))
                it.value()->setKeySequence(QKeySequence(shortcuts[it.key()].toString()));
        }
    }
    if (m_recordingFpsSpin && obj.contains("recordingFps"))
        m_recordingFpsSpin->setValue(obj["recordingFps"].toInt());
    if (m_recordingMaxSecSpin && obj.contains("recordingMaxSeconds"))
        m_recordingMaxSecSpin->setValue(obj["recordingMaxSeconds"].toInt());
    if (m_recordingLoopCombo && obj.contains("recordingLoop")) {
        int idx = m_recordingLoopCombo->findData(obj["recordingLoop"].toInt());
        if (idx < 0) idx = 0;
        m_recordingLoopCombo->setCurrentIndex(idx);
    }
    if (m_gifSizePresetCombo && obj.contains("recordingMaxSide"))
        selectGifMaxSide(m_gifSizePresetCombo, obj["recordingMaxSide"].toInt());
    if (m_recordingStartDelaySpin && obj.contains("recordingStartDelaySeconds"))
        m_recordingStartDelaySpin->setValue(obj["recordingStartDelaySeconds"].toInt());
    if (m_videoFpsSpin && obj.contains("videoRecordingFps"))
        m_videoFpsSpin->setValue(obj["videoRecordingFps"].toInt());
    if (m_videoMaxSecSpin && obj.contains("videoRecordingMaxSeconds"))
        m_videoMaxSecSpin->setValue(obj["videoRecordingMaxSeconds"].toInt());
    if (m_videoCrfSpin && obj.contains("videoRecordingCrf"))
        m_videoCrfSpin->setValue(obj["videoRecordingCrf"].toInt());
    // A preset without its raw values (hand-written file) still applies.
    if (obj.contains("gifQualityPreset") && !obj.contains("recordingFps") && !obj.contains("recordingMaxSide")) {
        const RecordingQualityPreset preset = recordingQualityPresetFromKey(obj["gifQualityPreset"].toString());
        if (preset != RecordingQualityPreset::Custom && m_recordingFpsSpin && m_gifSizePresetCombo) {
            const GifQualityValues values = gifQualityValues(preset);
            m_recordingFpsSpin->setValue(values.fps);
            m_gifSizePresetCombo->setCurrentIndex(qMax(0, m_gifSizePresetCombo->findData(values.maxSide)));
        }
    }
    if (obj.contains("videoQualityPreset") && !obj.contains("videoRecordingCrf") && !obj.contains("videoRecordingFps")) {
        const RecordingQualityPreset preset = recordingQualityPresetFromKey(obj["videoQualityPreset"].toString());
        if (preset != RecordingQualityPreset::Custom && m_videoCrfSpin && m_videoFpsSpin) {
            const VideoQualityValues values = videoQualityValues(preset);
            m_videoCrfSpin->setValue(values.crf);
            m_videoFpsSpin->setValue(values.fps);
        }
    }
    m_gifQualityCustomChosen = obj.contains("gifQualityPreset")
        && recordingQualityPresetFromKey(obj["gifQualityPreset"].toString()) == RecordingQualityPreset::Custom;
    m_videoQualityCustomChosen = obj.contains("videoQualityPreset")
        && recordingQualityPresetFromKey(obj["videoQualityPreset"].toString()) == RecordingQualityPreset::Custom;
    syncRecordingQualityPresets();
    if (m_recordingCopyToClipboardCheck && obj.contains("recordingCopyToClipboard"))
        m_recordingCopyToClipboardCheck->setChecked(obj["recordingCopyToClipboard"].toBool());
    if (m_videoHardwareEncodingCheck && obj.contains("videoHardwareEncoding"))
        m_videoHardwareEncodingCheck->setChecked(obj["videoHardwareEncoding"].toBool());
    if (m_videoDesktopAudioDeviceCombo && obj.contains("videoDesktopAudioDevice")) {
        const int idx = m_videoDesktopAudioDeviceCombo->findData(obj["videoDesktopAudioDevice"].toString());
        if (idx >= 0)
            m_videoDesktopAudioDeviceCombo->setCurrentIndex(idx);
    }
    if (m_videoDesktopAudioCheck && obj.contains("videoDesktopAudioEnabled"))
        m_videoDesktopAudioCheck->setChecked(obj["videoDesktopAudioEnabled"].toBool());
    if (m_videoMicrophoneCheck && obj.contains("videoMicrophoneEnabled"))
        m_videoMicrophoneCheck->setChecked(obj["videoMicrophoneEnabled"].toBool());
    if (m_videoDesktopVolumeSlider && obj.contains("videoDesktopAudioVolume"))
        m_videoDesktopVolumeSlider->setValue(obj["videoDesktopAudioVolume"].toInt());
    if (m_videoMicrophoneVolumeSlider && obj.contains("videoMicrophoneVolume"))
        m_videoMicrophoneVolumeSlider->setValue(obj["videoMicrophoneVolume"].toInt());
    if (m_videoMicrophoneDeviceCombo && obj.contains("videoMicrophoneDevice")) {
        MicrophoneSelector::select(m_videoMicrophoneDeviceCombo, obj["videoMicrophoneDevice"].toString());
    } else if (obj.contains("videoAudioMode")) {
        const QString mode = obj["videoAudioMode"].toString();
        if (m_videoDesktopAudioCheck)
            m_videoDesktopAudioCheck->setChecked(mode == QStringLiteral("desktop") || mode == QStringLiteral("both"));
        if (m_videoMicrophoneCheck)
            m_videoMicrophoneCheck->setChecked(mode == QStringLiteral("microphone") || mode == QStringLiteral("both"));
    }

    QMessageBox::information(this, TranslationManager::importSettings(), TranslationManager::importSuccess());
}

#ifdef Q_OS_LINUX
void SettingsDialog::onRemoveFromSystem()
{
    const bool package = LinuxUninstaller::currentInstallKind()
        == LinuxUninstallPolicy::InstallKind::Package;
    const auto answer = QMessageBox::question(
        this, TranslationManager::removeFromSystemTitle(),
        package ? TranslationManager::removeFromSystemConfirmPackage()
                : TranslationManager::removeFromSystemConfirm(),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer != QMessageBox::Yes)
        return;

    const LinuxUninstaller::Report report = LinuxUninstaller::run();
    QString message = package ? TranslationManager::removeFromSystemDonePackage()
                              : TranslationManager::removeFromSystemDone();
    if (report.errors.isEmpty()) {
        QMessageBox::information(this, TranslationManager::removeFromSystemTitle(), message);
    } else {
        message += QStringLiteral("\n\n") + TranslationManager::removeFromSystemErrors()
            + QLatin1Char('\n') + report.errors.join(QLatin1Char('\n'));
        QMessageBox::warning(this, TranslationManager::removeFromSystemTitle(), message);
    }

    // Removing the running AppImage is fine on Linux; the mounted image stays
    // readable until this process exits.
    reject();
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
}
#endif

void SettingsDialog::onThemeChanged()
{
    applyEShotApplicationTheme(*qApp, m_darkModeCheck->isChecked(),
                               m_highContrastCheck->isChecked());
}

void SettingsDialog::refreshAutoStartEntryAtStartup()
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    const QString text = linuxAutoStartEntryText();
    if (!LinuxAutoStartPolicy::entryEnabled(text))
        return;
    const QString target = LinuxAutoStartPolicy::entryExecutable(text);
    const QString current = linuxCurrentAutoStartExecutable();
    const QString integrated = QDir::home().filePath(QStringLiteral(".local/opt/EShot/EShot.AppImage"));
    if (!LinuxAutoStartPolicy::shouldRepointAtStartup(
            target, !target.isEmpty() && QFileInfo(target).isFile(), current, integrated)) {
        return;
    }
    qInfo() << "[AutoStart] pointing the autostart entry at" << current << "instead of" << target;
    if (!setAutoStartEnabled(true))
        qWarning() << "[AutoStart] could not update the autostart entry";
#else
    prefetchLegacyAutoStartTask();
#endif
}

bool SettingsDialog::applyAutoStart(bool enabled)
{
    // "Start as administrator" owns the login start; Settings changes it.
    if (WindowsElevatedStartup::isSupported()
        && QSettings("EShot", "EShot").value("runElevated", false).toBool())
        return true;
    if (enabled == isAutoStartEnabled() && !(enabled && autoStartEntryTargetsOtherCopy()))
        return true;
    return setAutoStartEnabled(enabled);
}

bool SettingsDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_searchEdit && event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        // Esc clears a search before it closes the dialog; Enter steps
        // through the matches instead of pressing Save.
        if (key->key() == Qt::Key_Escape && !m_searchEdit->text().isEmpty()) {
            m_searchEdit->clear();
            return true;
        }
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)
            && !m_searchEdit->text().trimmed().isEmpty()) {
            stepSearchMatch(key->modifiers() & Qt::ShiftModifier ? -1 : 1);
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void SettingsDialog::buildSearchIndex()
{
    m_searchEntries.clear();
    m_searchTabTitles.clear();
    m_searchTabFolded.clear();
    m_searchIndexLanguage = static_cast<int>(TranslationManager::currentLanguage());
    const QHash<QString, QString> english = SettingsSearch::englishIndex(m_searchIndexLanguage);
    auto foldWithEnglish = [&english](const QString &text) {
        const QString en = SettingsSearch::englishFor(english, text);
        const QString folded = SettingsSearch::fold(text);
        return en.isEmpty() ? folded : folded + QLatin1Char('\n') + en;
    };
    for (int tab = 0; tab < m_tabs->count(); ++tab) {
        m_searchTabTitles << m_tabs->tabText(tab);
        m_searchTabFolded << foldWithEnglish(m_tabs->tabText(tab));
        indexSearchWidget(m_tabs->widget(tab), tab, -1);
    }

    // A tip shared by many controls (every overlay shortcut field) says
    // nothing about any one of them, so it would only add noise.
    QHash<QString, int> tipUses;
    for (SearchEntry &entry : m_searchEntries) {
        entry.tips.removeDuplicates();
        for (const QString &tip : std::as_const(entry.tips))
            ++tipUses[tip];
    }
    for (SearchEntry &entry : m_searchEntries) {
        QStringList parts;
        for (const QString &text : std::as_const(entry.texts))
            parts << foldWithEnglish(text);
        for (const QString &tip : std::as_const(entry.tips)) {
            if (tipUses.value(tip) <= 2)
                parts << foldWithEnglish(tip);
        }
        entry.folded = parts.join(QLatin1Char('\n'));
        auto *overlay = static_cast<SearchOverlay *>(m_searchOverlays.value(entry.tab));
        for (const auto &widget : std::as_const(entry.widgets))
            overlay->watch(widget);
    }
}

// Adds the texts of a widget to the form row being indexed (row >= 0) or
// as an entry of its own, then walks its children in layout order.
void SettingsDialog::indexSearchWidget(QWidget *widget, int tab, int row)
{
    if (!widget)
        return;
    QStringList texts;
    QStringList tips;
    if (!widget->toolTip().isEmpty())
        tips << widget->toolTip();
    if (auto *group = qobject_cast<QGroupBox *>(widget)) {
        if (!group->title().isEmpty()) {
            SearchEntry entry;
            entry.tab = tab;
            entry.widgets = {group};
            entry.texts = {group->title()};
            entry.tips = tips;
            entry.groupTitle = true;
            m_searchEntries.append(entry);
        }
        if (group->layout())
            indexSearchLayout(group->layout(), tab, -1);
        return;
    }
    if (auto *label = qobject_cast<QLabel *>(widget)) {
        texts << plainLabelText(label);
    } else if (auto *button = qobject_cast<QAbstractButton *>(widget)) {
        texts << button->text();
    } else if (auto *combo = qobject_cast<QComboBox *>(widget)) {
        for (int i = 0; i < combo->count(); ++i)
            texts << combo->itemText(i);
    } else if (auto *list = qobject_cast<QListWidget *>(widget)) {
        for (int i = 0; i < list->count(); ++i)
            texts << list->item(i)->text();
    } else if (auto *edit = qobject_cast<QLineEdit *>(widget)) {
        if (!edit->placeholderText().isEmpty())
            tips << edit->placeholderText();
    }
    texts.removeAll(QString());
    if (!texts.isEmpty() || !tips.isEmpty()) {
        if (row >= 0) {
            m_searchEntries[row].texts += texts;
            m_searchEntries[row].tips += tips;
        } else {
            SearchEntry entry;
            entry.tab = tab;
            entry.widgets = {widget};
            entry.texts = texts;
            entry.tips = tips;
            m_searchEntries.append(entry);
        }
    }
    if (auto *scroll = qobject_cast<QScrollArea *>(widget))
        indexSearchWidget(scroll->widget(), tab, row);
    else if (widget->layout())
        indexSearchLayout(widget->layout(), tab, row);
}

void SettingsDialog::indexSearchLayout(QLayout *layout, int tab, int row)
{
    // A label and its field form one row: "Delay:" finds the spin box too.
    auto startRow = [this, tab](QLabel *label) {
        indexSearchWidget(label, tab, -1);
        return int(m_searchEntries.size()) - 1;
    };
    if (auto *form = qobject_cast<QFormLayout *>(layout)) {
        for (int r = 0; r < form->rowCount(); ++r) {
            QLayoutItem *labelItem = form->itemAt(r, QFormLayout::LabelRole);
            auto *label = labelItem ? qobject_cast<QLabel *>(labelItem->widget()) : nullptr;
            int fieldRow = row;
            if (label && row < 0 && !plainLabelText(label).isEmpty())
                fieldRow = startRow(label);
            else if (labelItem)
                indexSearchWidget(labelItem->widget(), tab, row);
            for (auto role : {QFormLayout::FieldRole, QFormLayout::SpanningRole}) {
                QLayoutItem *item = form->itemAt(r, role);
                if (!item)
                    continue;
                if (fieldRow != row) {
                    if (item->widget()) {
                        m_searchEntries[fieldRow].widgets << item->widget();
                    } else if (QLayout *fieldLayout = item->layout()) {
                        for (int i = 0; i < fieldLayout->count(); ++i) {
                            if (QWidget *part = fieldLayout->itemAt(i)->widget())
                                m_searchEntries[fieldRow].widgets << part;
                        }
                    }
                }
                if (item->widget())
                    indexSearchWidget(item->widget(), tab, fieldRow);
                else if (item->layout())
                    indexSearchLayout(item->layout(), tab, fieldRow);
            }
        }
        return;
    }
    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem *item = layout->itemAt(i);
        if (QLayout *child = item->layout()) {
            indexSearchLayout(child, tab, row);
            continue;
        }
        QWidget *widget = item->widget();
        auto *label = qobject_cast<QLabel *>(widget);
        QLayoutItem *next = i + 1 < layout->count() ? layout->itemAt(i + 1) : nullptr;
        QWidget *field = next ? next->widget() : nullptr;
        if (label && row < 0 && field && isSearchField(field) && !plainLabelText(label).isEmpty()) {
            const int pairRow = startRow(label);
            m_searchEntries[pairRow].widgets << field;
            indexSearchWidget(field, tab, pairRow);
            ++i;
            continue;
        }
        indexSearchWidget(widget, tab, row);
    }
}

// False for settings hidden on this system or in this state (the update
// box, platform rows); the collapsed advanced video options still count
// because the search opens them.
bool SettingsDialog::searchEntryShown(const SearchEntry &entry) const
{
    QWidget *page = m_tabs->widget(entry.tab);
    QWidget *widget = entry.widgets.value(0);
    if (!widget)
        return false;
    for (QWidget *w = widget; w && w != page; w = w->parentWidget()) {
        if (w->isHidden() && w != m_videoAdvanced)
            return false;
    }
    return true;
}

QRect SettingsDialog::searchEntryRect(const SearchEntry &entry, QWidget *host) const
{
    QRect rect;
    for (const auto &widget : entry.widgets) {
        if (!widget || !widget->isVisibleTo(host))
            continue;
        QRect part(widget->mapTo(host, QPoint(0, 0)), widget->size());
        if (entry.groupTitle) {
            // Only the title of a group, not the whole box.
            auto *group = static_cast<QGroupBox *>(widget.data());
            QStyleOptionGroupBox option;
            option.initFrom(group);
            option.text = group->title();
            option.lineWidth = 1;
            option.textAlignment = group->alignment();
            option.subControls = QStyle::SC_GroupBoxFrame | QStyle::SC_GroupBoxLabel;
            const QRect title = group->style()->subControlRect(
                QStyle::CC_GroupBox, &option, QStyle::SC_GroupBoxLabel, group);
            if (title.isValid())
                part = title.translated(part.topLeft());
        }
        rect = rect.united(part);
    }
    return rect;
}

void SettingsDialog::paintSearchMarks(QPainter &painter, int tab, QWidget *host) const
{
    const QPalette palette = host->palette();
    QColor shade = palette.color(QPalette::Window);
    shade.setAlpha(150);
    for (const auto &group : m_searchDimmedGroups.value(tab)) {
        if (group && group->isVisibleTo(host))
            painter.fillRect(QRect(group->mapTo(host, QPoint(0, 0)), group->size()), shade);
    }
    const QColor accent = palette.color(QPalette::Highlight);
    const QRectF bounds = QRectF(host->rect()).adjusted(1, 1, -1, -1);
    for (int i = 0; i < m_searchMatches.size(); ++i) {
        const SearchEntry &entry = m_searchEntries[m_searchMatches[i]];
        if (entry.tab != tab)
            continue;
        const QRect rect = searchEntryRect(entry, host);
        if (rect.isEmpty())
            continue;
        const bool current = i == m_currentSearchMatch;
        QColor fill = accent;
        fill.setAlpha(current ? 56 : 26);
        QColor line = accent;
        line.setAlpha(current ? 255 : 140);
        painter.setPen(QPen(line, current ? 2.0 : 1.0));
        painter.setBrush(fill);
        painter.drawRoundedRect(QRectF(rect).adjusted(-4.5, -2.5, 4.5, 2.5).intersected(bounds), 4, 4);
    }
}

void SettingsDialog::applySearch(const QString &query)
{
    const QStringList terms = SettingsSearch::terms(query);
    const bool active = !terms.isEmpty();
    const bool starting = active && m_searchTabDimmed.isEmpty();
    if (starting || (active && m_searchIndexLanguage != static_cast<int>(TranslationManager::currentLanguage())))
        buildSearchIndex();

    m_searchMatches.clear();
    QVector<int> counts(m_tabs->count(), 0);
    if (active) {
        for (int i = 0; i < m_searchEntries.size(); ++i) {
            const SearchEntry &entry = m_searchEntries[i];
            if (SettingsSearch::matches(entry.folded, terms) && searchEntryShown(entry)) {
                m_searchMatches.append(i);
                ++counts[entry.tab];
            }
        }
    }

    // Open the collapsed advanced video options while they hold a match and
    // close them again afterwards if the search opened them.
    bool advancedMatch = false;
    for (int i : std::as_const(m_searchMatches)) {
        QWidget *widget = m_searchEntries[i].widgets.value(0);
        advancedMatch = advancedMatch || (widget && m_videoAdvanced && m_videoAdvanced->isAncestorOf(widget));
    }
    if (m_videoAdvancedToggle) {
        if (advancedMatch && !m_videoAdvancedToggle->isChecked()) {
            m_videoAdvancedToggle->setChecked(true);
            m_searchOpenedVideoAdvanced = true;
        } else if (!advancedMatch && m_searchOpenedVideoAdvanced) {
            m_videoAdvancedToggle->setChecked(false);
            m_searchOpenedVideoAdvanced = false;
        }
    }

    m_searchTabDimmed = QVector<bool>(active ? m_tabs->count() : 0, false);
    m_searchDimmedGroups = QVector<QVector<QPointer<QWidget>>>(active ? m_tabs->count() : 0);
    for (int tab = 0; tab < m_tabs->count() && tab < m_searchTabTitles.size(); ++tab) {
        const QString &title = m_searchTabTitles[tab];
        m_tabs->setTabText(tab, counts[tab] > 0 ? QStringLiteral("%1 (%2)").arg(title).arg(counts[tab]) : title);
        if (!active)
            continue;
        m_searchTabDimmed[tab] = counts[tab] == 0 && !SettingsSearch::matches(m_searchTabFolded.value(tab), terms);
        if (counts[tab] == 0)
            continue;
        // Dim the groups without a match so the matching ones stand out.
        QVector<QPointer<QWidget>> &dimmed = m_searchDimmedGroups[tab];
        const auto groups = m_tabs->widget(tab)->findChildren<QGroupBox *>();
        for (QGroupBox *group : groups) {
            bool keep = false;
            for (int i : std::as_const(m_searchMatches)) {
                const SearchEntry &entry = m_searchEntries[i];
                QWidget *widget = entry.widgets.value(0);
                if (entry.tab == tab && widget
                    && (widget == group || group->isAncestorOf(widget)
                        || (entry.groupTitle && widget->isAncestorOf(group)))) {
                    keep = true;
                    break;
                }
            }
            for (const auto &outer : std::as_const(dimmed))
                keep = keep || (outer && outer->isAncestorOf(group));
            if (!keep)
                dimmed << group;
        }
    }
    if (!active) {
        m_searchTabDimmed.clear();
        m_searchDimmedGroups.clear();
    }

    m_currentSearchMatch = -1;
    for (int i = 0; i < m_searchMatches.size() && m_currentSearchMatch < 0; ++i) {
        if (m_searchEntries[m_searchMatches[i]].tab == m_tabs->currentIndex())
            m_currentSearchMatch = i;
    }
    if (m_currentSearchMatch < 0 && !m_searchMatches.isEmpty())
        m_currentSearchMatch = 0;

    m_searchCountLabel->setText(active && m_searchMatches.isEmpty()
                                    ? TranslationManager::tr("settingsSearchNoResults") : QString());
    for (QWidget *overlay : std::as_const(m_searchOverlays)) {
        overlay->setVisible(active);
        overlay->raise();
        overlay->update();
    }
    m_searchTabBarOverlay->setVisible(active);
    m_searchTabBarOverlay->raise();
    m_searchTabBarOverlay->update();
    showCurrentSearchMatch();
}

void SettingsDialog::stepSearchMatch(int delta)
{
    if (m_searchMatches.isEmpty())
        return;
    const int count = m_searchMatches.size();
    m_currentSearchMatch = ((m_currentSearchMatch + delta) % count + count) % count;
    showCurrentSearchMatch();
}

void SettingsDialog::showCurrentSearchMatch()
{
    if (m_currentSearchMatch < 0 || m_currentSearchMatch >= m_searchMatches.size())
        return;
    const SearchEntry &entry = m_searchEntries[m_searchMatches[m_currentSearchMatch]];
    if (m_tabs->currentIndex() != entry.tab)
        m_tabs->setCurrentIndex(entry.tab);
    m_searchCountLabel->setText(QStringLiteral("%1/%2").arg(m_currentSearchMatch + 1).arg(m_searchMatches.size()));
    for (QWidget *overlay : std::as_const(m_searchOverlays))
        overlay->update();
    // Scroll once the layouts settle (a tab just shown, options just opened)
    // and bring a match that is out of view to the middle.
    QTimer::singleShot(0, this, [this, entry]() {
        auto *scroll = m_tabs->currentWidget()->findChild<QScrollArea *>();
        if (!scroll || !scroll->widget())
            return;
        const QRect rect = searchEntryRect(entry, scroll->widget());
        QScrollBar *bar = scroll->verticalScrollBar();
        const QRect shown(0, bar->value() + 8, scroll->widget()->width(), scroll->viewport()->height() - 16);
        if (rect.isValid() && !shown.contains(rect))
            bar->setValue(rect.center().y() - scroll->viewport()->height() / 2);
    });
}
