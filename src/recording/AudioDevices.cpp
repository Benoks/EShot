#include "AudioDevices.h"
#include "LinuxRecordingSupport.h"

#include <QFutureWatcher>
#include <QPromise>
#include <QCoreApplication>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSharedPointer>
#include <QThreadPool>

#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#ifdef __MINGW32__
#include <initguid.h>
#endif
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#endif

namespace {
// DirectShow lists wave devices by their WAVEINCAPS name, which is cut to
// MAXPNAMELEN - 1 characters on many systems.
constexpr int DshowTruncatedNameLength = 31;

int uniqueCandidate(const QList<int> &candidates)
{
    return candidates.size() == 1 ? candidates.first() : -1;
}

int findDshowDevice(const QList<DshowAudioDevice> &devices, const QString &name)
{
    if (name.isEmpty())
        return -1;
    for (int i = 0; i < devices.size(); ++i) {
        const DshowAudioDevice &device = devices.at(i);
        if (device.name.compare(name, Qt::CaseInsensitive) == 0
            || (!device.alternativeName.isEmpty()
                && device.alternativeName.compare(name, Qt::CaseInsensitive) == 0))
            return i;
    }

    QList<int> truncated;
    for (int i = 0; i < devices.size(); ++i) {
        const QString &listed = devices.at(i).name;
        if (listed.size() >= DshowTruncatedNameLength - 1 && name.size() > listed.size()
            && name.startsWith(listed, Qt::CaseInsensitive))
            truncated.append(i);
    }
    if (const int index = uniqueCandidate(truncated); index >= 0)
        return index;

    // Older versions stored the endpoint's interface name ("Realtek(R) Audio")
    // or its description ("Microphone"); DirectShow shows "Description (Interface)".
    QList<int> partial;
    for (int i = 0; i < devices.size(); ++i) {
        const QString &listed = devices.at(i).name;
        if (listed.endsWith(QStringLiteral("(%1)").arg(name), Qt::CaseInsensitive)
            || listed.startsWith(name + QStringLiteral(" ("), Qt::CaseInsensitive))
            partial.append(i);
    }
    return uniqueCandidate(partial);
}

// Only the worker runs on the thread pool. The watcher and callback belong
// to the requesting thread, and can disappear while the scan is in flight.
template<typename Result, typename Worker, typename Callback>
void scanAsync(QObject *context, Worker worker, Callback callback, const QString &name = {})
{
    using Watcher = QFutureWatcher<Result>;
    auto *watcher = new Watcher(context);
    watcher->setObjectName(name);
    QObject::connect(watcher, &Watcher::finished, context, [watcher, callback]() {
        watcher->deleteLater();
        callback(watcher->result());
    });
    // Qt 6.2 takes a copyable std::function, but QPromise is move-only.
    const auto promise = QSharedPointer<QPromise<Result>>::create();
    promise->start();
    watcher->setFuture(promise->future());
    QThreadPool::globalInstance()->start([promise, worker]() {
        promise->addResult(worker());
        promise->finish();
    });
}

#ifndef Q_OS_WIN
RecordingAudioDevices scanLinuxMicrophones()
{
    RecordingAudioDevices result;
    result.microphones = discoverLinuxMicrophoneDevices(&result.discoveryOk);
    return result;
}
#else
struct PendingDshowRequest {
    QPointer<QObject> context;
    std::function<void(const QList<DshowAudioDevice> &)> callback;
};

QList<DshowAudioDevice> enumerateDshowAudioDevices(const QString &ffmpegPath)
{
    // Runs on a worker thread: DirectShow enumeration can take seconds while
    // drivers wake up, which used to freeze the UI at recording start.
    QProcess process;
    process.setProgram(ffmpegPath);
    process.setArguments({QStringLiteral("-hide_banner"), QStringLiteral("-list_devices"), QStringLiteral("true"),
                          QStringLiteral("-f"), QStringLiteral("dshow"), QStringLiteral("-i"), QStringLiteral("dummy")});
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start();
    if (!process.waitForFinished(8000)) {
        process.kill();
        process.waitForFinished(1000);
    }
    // FFmpeg prints device names as UTF-8.
    return parseDshowAudioDeviceList(QString::fromUtf8(process.readAll()));
}

// The cache and subscribers live entirely on the GUI thread. One FFmpeg
// process serves simultaneous UI and recording requests for the same binary.
void requestDshowDevices(const QString &ffmpegPath, QObject *context, bool refreshCached,
                         const std::function<void(const QList<DshowAudioDevice> &)> &callback)
{
    static QHash<QString, QList<DshowAudioDevice>> cache;
    static QHash<QString, QList<PendingDshowRequest>> pending;
    if (!context || !callback)
        return;
    if (ffmpegPath.isEmpty()) {
        callback({});
        return;
    }
    const auto cached = cache.value(ffmpegPath);
    if (!cached.isEmpty() && !refreshCached) {
        callback(cached);
        return;
    }
    auto &requests = pending[ffmpegPath];
    requests.append(PendingDshowRequest{QPointer<QObject>(context), callback});
    if (requests.size() == 1) {
        scanAsync<QList<DshowAudioDevice>>(QCoreApplication::instance(), [ffmpegPath]() {
            return enumerateDshowAudioDevices(ffmpegPath);
        }, [ffmpegPath](const QList<DshowAudioDevice> &found) {
            // A driver may still be waking up. Keep the last good list.
            if (!found.isEmpty())
                cache.insert(ffmpegPath, found);
            const auto devices = cache.value(ffmpegPath);
            const auto ready = pending.take(ffmpegPath);
            for (const PendingDshowRequest &request : ready) {
                if (request.context && request.callback)
                    request.callback(devices);
            }
        });
    }
    if (!cached.isEmpty())
        callback(cached);
}

QString windowsDefaultCaptureDeviceName();
#endif
}

QString defaultDesktopAudioDevice()
{
#ifdef Q_OS_WIN
    return QStringLiteral("__wasapi__");
#else
    return QStringLiteral("@DEFAULT_MONITOR@");
#endif
}

void requestMicrophoneDevices(const QString &ffmpegPath, QObject *context,
                              const std::function<void(const MicrophoneList &)> &callback)
{
#ifdef Q_OS_WIN
    requestDshowAudioDevices(ffmpegPath, context, [callback](const QList<DshowAudioDevice> &devices) {
        callback(dshowMicrophoneDevices(devices));
    });
#else
    Q_UNUSED(ffmpegPath);
    // Coalesce repeated drawer openings. The watcher belongs to the UI,
    // while the worker captures no widgets and can safely outlive the window.
    const auto name = QStringLiteral("eshotMicrophoneScan");
    if (context->findChild<QObject *>(name, Qt::FindDirectChildrenOnly))
        return;
    scanAsync<RecordingAudioDevices>(context, scanLinuxMicrophones,
        [callback](const RecordingAudioDevices &result) { callback(result.microphones); }, name);
#endif
}

QList<DshowAudioDevice> parseDshowAudioDeviceList(const QString &listDevicesOutput)
{
    static const QRegularExpression alternativeRe(QStringLiteral("Alternative name\\s+\"([^\"]+)\""));
    static const QRegularExpression deviceRe(QStringLiteral("\"([^\"]+)\"\\s*(?:\\(([^)]*)\\))?\\s*$"));

    enum class Section { Unknown, Video, Audio };
    Section section = Section::Unknown;
    QList<DshowAudioDevice> devices;
    bool lastWasNewAudioDevice = false;
    for (const QString &rawLine : listDevicesOutput.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.contains(QStringLiteral("DirectShow video devices"), Qt::CaseInsensitive)) {
            section = Section::Video;
            lastWasNewAudioDevice = false;
            continue;
        }
        if (line.contains(QStringLiteral("DirectShow audio devices"), Qt::CaseInsensitive)) {
            section = Section::Audio;
            lastWasNewAudioDevice = false;
            continue;
        }
        const QRegularExpressionMatch alternative = alternativeRe.match(line);
        if (alternative.hasMatch()) {
            if (lastWasNewAudioDevice && devices.last().alternativeName.isEmpty())
                devices.last().alternativeName = alternative.captured(1).trimmed();
            lastWasNewAudioDevice = false;
            continue;
        }
        const QRegularExpressionMatch device = deviceRe.match(line);
        if (!device.hasMatch()) {
            lastWasNewAudioDevice = false;
            continue;
        }
        const QString type = device.captured(2).trimmed().toLower();
        const bool isAudio = type.isEmpty() ? section == Section::Audio
                                            : type.contains(QStringLiteral("audio"));
        lastWasNewAudioDevice = false;
        if (!isAudio)
            continue;
        const QString name = device.captured(1).trimmed();
        if (name.isEmpty())
            continue;
        bool duplicate = false;
        for (const DshowAudioDevice &known : std::as_const(devices)) {
            if (known.name.compare(name, Qt::CaseInsensitive) == 0) {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
            continue;
        devices.append({name, QString()});
        lastWasNewAudioDevice = true;
    }
    return devices;
}

QStringList parseDshowAudioDevices(const QString &listDevicesOutput)
{
    QStringList names;
    for (const DshowAudioDevice &device : parseDshowAudioDeviceList(listDevicesOutput))
        names.append(device.name);
    return names;
}

bool isLoopbackAudioDeviceName(const QString &name)
{
    static const QStringList markers = {
        QStringLiteral("virtual-audio-capturer"),
        QStringLiteral("stereo mix"),
        QStringLiteral("stereomix"),
        QStringLiteral("what u hear"),
        QStringLiteral("loopback"),
        QStringLiteral("wave out"),
        QStringLiteral("stereo karışımı"),
        QStringLiteral("mixage stéréo"),
        QStringLiteral("mezcla estéreo"),
        QStringLiteral("ステレオ ミキサー"),
        QStringLiteral("立体声混音"),
        QStringLiteral("стерео микшер"),
    };
    const QString lower = name.toLower();
    for (const QString &marker : markers) {
        if (lower.contains(marker))
            return true;
    }
    return false;
}

QList<QPair<QString, QString>> dshowMicrophoneDevices(const QList<DshowAudioDevice> &devices)
{
    QList<QPair<QString, QString>> microphones;
    for (const DshowAudioDevice &device : devices) {
        if (!isLoopbackAudioDeviceName(device.name))
            microphones.append(qMakePair(device.name, device.name));
    }
    return microphones;
}

QStringList dshowDesktopAudioDevices(const QList<DshowAudioDevice> &devices)
{
    QStringList desktop;
    for (const DshowAudioDevice &device : devices) {
        if (isLoopbackAudioDeviceName(device.name))
            desktop.append(device.name);
    }
    return desktop;
}

int resolveDshowAudioDevice(const QList<DshowAudioDevice> &devices, const QString &configured,
                            const QString &defaultCaptureName)
{
    const QString wanted = configured.trimmed();
    const bool useDefault = wanted.isEmpty()
        || wanted.compare(QStringLiteral("default"), Qt::CaseInsensitive) == 0;
    if (!useDefault)
        return findDshowDevice(devices, wanted);

    const int index = findDshowDevice(devices, defaultCaptureName.trimmed());
    if (index >= 0)
        return index;
    for (int i = 0; i < devices.size(); ++i) {
        if (!isLoopbackAudioDeviceName(devices.at(i).name))
            return i;
    }
    return -1;
}

QString dshowAudioInputName(const DshowAudioDevice &device)
{
    return device.alternativeName.isEmpty() ? device.name : device.alternativeName;
}

void requestDshowAudioDevices(const QString &ffmpegPath, QObject *context,
                              const std::function<void(const QList<DshowAudioDevice> &)> &callback)
{
#ifdef Q_OS_WIN
    requestDshowDevices(ffmpegPath, context, true, callback);
#else
    Q_UNUSED(ffmpegPath);
    Q_UNUSED(context);
    if (callback)
        callback({});
#endif
}

void requestRecordingAudioDevices(const QString &ffmpegPath, bool needDefaultCapture,
                                  QObject *context,
                                  const std::function<void(const RecordingAudioDevices &)> &callback)
{
#ifdef Q_OS_WIN
    requestDshowDevices(ffmpegPath, context, false,
        [context, needDefaultCapture, callback](const QList<DshowAudioDevice> &devices) {
            if (!needDefaultCapture || devices.isEmpty()) {
                callback({devices, {}});
                return;
            }
            // Resolve the current Windows default, even for a cached list.
            scanAsync<QString>(context, windowsDefaultCaptureDeviceName,
                [devices, callback](const QString &name) { callback({devices, name}); });
        });
#else
    Q_UNUSED(ffmpegPath);
    Q_UNUSED(needDefaultCapture);
    scanAsync<RecordingAudioDevices>(context, scanLinuxMicrophones, callback);
#endif
}

#ifdef Q_OS_WIN
namespace {
QString windowsDefaultCaptureDeviceName()
{
    QString name;
    HRESULT initHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool shouldUninit = SUCCEEDED(initHr);
    if (FAILED(initHr) && initHr != RPC_E_CHANGED_MODE)
        return name;

    IMMDeviceEnumerator *enumerator = nullptr;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                  __uuidof(IMMDeviceEnumerator),
                                  reinterpret_cast<void **>(&enumerator));
    if (SUCCEEDED(hr) && enumerator) {
        IMMDevice *device = nullptr;
        if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, &device)) && device) {
            IPropertyStore *store = nullptr;
            if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) && store) {
                PROPVARIANT value;
                PropVariantInit(&value);
                if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value))
                    && value.vt == VT_LPWSTR && value.pwszVal)
                    name = QString::fromWCharArray(value.pwszVal).trimmed();
                PropVariantClear(&value);
                store->Release();
            }
            device->Release();
        }
        enumerator->Release();
    }
    if (shouldUninit)
        CoUninitialize();
    return name;
}
}
#endif
