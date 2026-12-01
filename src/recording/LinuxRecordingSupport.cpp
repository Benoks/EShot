#include "LinuxRecordingSupport.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QThreadPool>

#include <cmath>
#include <mutex>

QString pipeWireSourcePath(uint nodeId, quint64 pipewireSerial, bool targetObjectSupported)
{
    if (pipewireSerial > 0 && (targetObjectSupported || nodeId == 0))
        return QStringLiteral("target-object=%1").arg(pipewireSerial);
    return nodeId > 0 ? QStringLiteral("path=%1").arg(nodeId) : QString();
}

namespace {
// The real scale behind a logical -> physical rect mapping. The physical
// rect was rounded, so the plain ratio is a little off (2561 / 1707 for a
// 1.5 scale); desktops offer scales in 5% steps, so snap to the step that
// still rounds to the same physical size.
qreal displayScale(int logical, int physical)
{
    const qreal ratio = physical / static_cast<qreal>(logical);
    const qreal snapped = qRound(ratio * 20.0) / 20.0;
    return qRound(logical * snapped) == physical ? snapped : ratio;
}

// Smallest frame size the compositor can be sending. It rounds its own
// logical size from the pixel size, so a fractional scale leaves the pixel
// size uncertain by one (1707 x 1.5 = 2560.5 is really 2560).
int minimumStreamPixels(int logical, qreal scale)
{
    const qreal exact = logical * scale;
    if (qFuzzyCompare(exact, qRound(exact) * 1.0))
        return qRound(exact);
    return static_cast<int>(std::ceil(exact - scale / 2.0 - 1e-9));
}
}

PortalCropGeometry portalCropGeometry(const QRect &captureRect,
                                      const QRect &displayRect,
                                      const QPoint &streamPosition,
                                      const QSize &streamDisplaySize,
                                      const QSize &requestedOutputSize)
{
    PortalCropGeometry geometry;
    if (!captureRect.isValid() || !requestedOutputSize.isValid())
        return geometry;

    QSize sourcePixelSize;
    QSize regionSize = captureRect.size();
    if (displayRect.isValid() && streamDisplaySize.isValid()) {
        const QRect streamDisplayRect(streamPosition, streamDisplaySize);
        if (!streamDisplayRect.contains(displayRect))
            return geometry;

        const qreal scaleX = displayScale(displayRect.width(), captureRect.width());
        const qreal scaleY = displayScale(displayRect.height(), captureRect.height());
        sourcePixelSize = QSize(minimumStreamPixels(streamDisplaySize.width(), scaleX),
                                minimumStreamPixels(streamDisplaySize.height(), scaleY));
        geometry.left = qRound((displayRect.x() - streamPosition.x()) * scaleX);
        geometry.top = qRound((displayRect.y() - streamPosition.y()) * scaleY);
        // A region that reaches the screen edge was rounded up past the
        // real frame by a pixel or two; keep it inside.
        const int overflowX = geometry.left + regionSize.width() - sourcePixelSize.width();
        const int overflowY = geometry.top + regionSize.height() - sourcePixelSize.height();
        if (overflowX > 0 && overflowX <= 2)
            regionSize.rwidth() -= overflowX;
        if (overflowY > 0 && overflowY <= 2)
            regionSize.rheight() -= overflowY;
    } else {
        sourcePixelSize = streamDisplaySize.isValid() ? streamDisplaySize : captureRect.size();
        geometry.left = captureRect.x() - streamPosition.x();
        geometry.top = captureRect.y() - streamPosition.y();
    }

    if (geometry.left < 0 || geometry.top < 0
        || geometry.left + regionSize.width() > sourcePixelSize.width()
        || geometry.top + regionSize.height() > sourcePixelSize.height()) {
        return {};
    }

    int cropWidth = regionSize.width();
    int cropHeight = regionSize.height();
    geometry.right = sourcePixelSize.width() - geometry.left - cropWidth;
    geometry.bottom = sourcePixelSize.height() - geometry.top - cropHeight;
    // H.264 needs even dimensions. Grow an odd crop by one source pixel (or
    // shrink it at the stream edge) instead of rescaling W to W-1, which
    // blurs every frame.
    if (cropWidth % 2 != 0) {
        if (geometry.right > 0) {
            ++cropWidth;
            --geometry.right;
        } else {
            --cropWidth;
            ++geometry.right;
        }
    }
    if (cropHeight % 2 != 0) {
        if (geometry.bottom > 0) {
            ++cropHeight;
            --geometry.bottom;
        } else {
            --cropHeight;
            ++geometry.bottom;
        }
    }
    if (cropWidth < 2 || cropHeight < 2)
        return {};
    geometry.cropSize = QSize(cropWidth, cropHeight);

    const bool downscale = requestedOutputSize.width() < regionSize.width()
        || requestedOutputSize.height() < regionSize.height();
    geometry.outputSize = downscale
        ? evenRecordingSize(QSize(qMin(requestedOutputSize.width(), cropWidth),
                                  qMin(requestedOutputSize.height(), cropHeight)))
        : geometry.cropSize;
    geometry.needsScale = geometry.outputSize != geometry.cropSize;
    geometry.valid = geometry.outputSize.isValid();
    return geometry;
}

PortalCropGeometry portalScreenCropGeometry(const QRect &captureRect,
                                            const QRect &displayRect,
                                            const QRect &screenGeometry,
                                            const QPoint &streamPosition,
                                            const QSize &streamSize,
                                            const QSize &requestedOutputSize)
{
    const bool qtSeesPixels = screenGeometry.isValid() && streamSize.isValid()
        && screenGeometry.size() != streamSize
        && captureRect.size() == displayRect.size()
        && screenGeometry.contains(displayRect.center())
        // Same shape, so the stream really is this screen.
        && qAbs(qint64(screenGeometry.width()) * streamSize.height()
                - qint64(screenGeometry.height()) * streamSize.width())
            <= qint64(screenGeometry.width()) * streamSize.height() / 100;
    if (!qtSeesPixels) {
        return portalCropGeometry(captureRect, displayRect, streamPosition, streamSize,
                                  requestedOutputSize);
    }
    return portalCropGeometry(captureRect.translated(-screenGeometry.topLeft()), QRect(),
                              QPoint(0, 0), screenGeometry.size(), requestedOutputSize);
}

QSize evenRecordingSize(const QSize &size)
{
    if (!size.isValid()) return QSize();
    return QSize(qMax(8, size.width() - (size.width() % 2)),
                 qMax(8, size.height() - (size.height() % 2)));
}

QString gstFailureReason(const QString &log)
{
    QStringList errors;
    QString last;
    for (const QString &rawLine : log.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;
        last = line;
        if (line.startsWith(QStringLiteral("ERROR")))
            errors.append(line);
    }
    return errors.isEmpty() ? last : errors.join(QLatin1Char('\n'));
}

bool gstPipelineReachedPlaying(const QString &log)
{
    return log.contains(QStringLiteral("Setting pipeline to PLAYING"));
}

namespace {
bool catalogHasElement(const QStringList &availableElements, const QString &name)
{
    for (const QString &element : availableElements) {
        if (element == name)
            return true;

        // `gst-inspect-1.0` without an element argument prints catalog
        // rows as "plugin: element: description". Accept that form too
        // so the fast, single-process discovery path sees installed
        // elements instead of treating the full row as an element name.
        const int firstColon = element.indexOf(QLatin1Char(':'));
        const int secondColon = firstColon < 0
            ? -1
            : element.indexOf(QLatin1Char(':'), firstColon + 1);
        if (firstColon >= 0 && secondColon > firstColon
            && element.mid(firstColon + 1, secondColon - firstColon - 1).trimmed() == name) {
            return true;
        }
    }
    return false;
}

QString firstAvailable(const QStringList &availableElements, const QStringList &preference)
{
    for (const QString &name : preference) {
        if (catalogHasElement(availableElements, name))
            return name;
    }
    return {};
}

struct GstInspectCache {
    // Guards the hashes below.
    std::mutex dataMutex;
    // Held while gst-inspect runs, so a lookup on the GUI thread waits for
    // the background warm-up instead of running the same process again.
    std::recursive_mutex fetchMutex;
    QHash<QString, QStringList> elements;
    // "<program>\n<element>" -> property names.
    QHash<QString, QStringList> properties;
};

GstInspectCache &gstInspectCache()
{
    static GstInspectCache cache;
    return cache;
}

QString gstInspectProgram(const QString &inspectProgram)
{
    return inspectProgram.isEmpty() ? QStringLiteral("gst-inspect-1.0") : inspectProgram;
}

// Runs gst-inspect with English messages; empty on failure.
bool runGstInspect(const QString &program, const QStringList &arguments, int timeoutMs,
                   QString *output)
{
    QProcess inspect;
    inspect.setProgram(program);
    inspect.setArguments(arguments);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LANGUAGE"), QStringLiteral("en"));
    inspect.setProcessEnvironment(env);
    inspect.setStandardErrorFile(QProcess::nullDevice());
    inspect.start();
    bool finished = inspect.waitForStarted(2000);
    if (finished && !inspect.waitForFinished(timeoutMs)) {
        inspect.kill();
        inspect.waitForFinished(1000);
        finished = false;
    }
    if (!finished || inspect.exitStatus() != QProcess::NormalExit || inspect.exitCode() != 0)
        return false;
    if (output)
        *output = QString::fromLocal8Bit(inspect.readAllStandardOutput());
    return true;
}
}

QString preferredGstAacEncoder(const QStringList &availableElements)
{
    return firstAvailable(availableElements,
                          {QStringLiteral("fdkaacenc"), QStringLiteral("avenc_aac"),
                           QStringLiteral("faac"), QStringLiteral("voaacenc")});
}

QString preferredGstH264Encoder(const QStringList &availableElements)
{
    return firstAvailable(availableElements,
                          {QStringLiteral("x264enc"), QStringLiteral("openh264enc")});
}

QStringList gstElementNamesFromInspect(const QString &inspectOutput)
{
    QStringList names;
    for (const QString &line : inspectOutput.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const int firstColon = line.indexOf(QLatin1Char(':'));
        if (firstColon <= 0)
            continue;
        const int secondColon = line.indexOf(QLatin1Char(':'), firstColon + 1);
        if (secondColon < 0)
            continue;
        const QString name = line.mid(firstColon + 1, secondColon - firstColon - 1).trimmed();
        if (!name.isEmpty() && !name.contains(QLatin1Char(' ')))
            names.append(name);
    }
    names.removeDuplicates();
    return names;
}

QStringList missingPortalRecordingElements(const QStringList &availableElements,
                                           bool withAudio, bool mixesAudio,
                                           bool joinsSegments)
{
    QStringList required = {
        QStringLiteral("pipewiresrc"), QStringLiteral("videorate"),
        QStringLiteral("videocrop"), QStringLiteral("videoconvert"),
        QStringLiteral("h264parse"), QStringLiteral("mp4mux")
    };
    if (joinsSegments)
        required << QStringLiteral("splitmuxsrc");
    if (withAudio) {
        required << QStringLiteral("pulsesrc") << QStringLiteral("audioconvert")
                 << QStringLiteral("audioresample") << QStringLiteral("volume");
        if (mixesAudio)
            required << QStringLiteral("audiomixer");
    }

    QStringList missing;
    for (const QString &element : std::as_const(required)) {
        if (!catalogHasElement(availableElements, element))
            missing << element;
    }
    if (preferredGstH264Encoder(availableElements).isEmpty())
        missing << QStringLiteral("x264enc");
    if (withAudio && preferredGstAacEncoder(availableElements).isEmpty())
        missing << QStringLiteral("avenc_aac/fdkaacenc/faac/voaacenc");
    return missing;
}

QString gstMissingElementsReason(const QStringList &missingElements)
{
    return QStringLiteral("missing gstreamer elements: %1")
        .arg(missingElements.join(QStringLiteral(", ")));
}

QString gstInspectFailedReason()
{
    return QStringLiteral("gst-inspect-1.0 could not list the GStreamer plugins");
}

QString portalTimedOutReason()
{
    return QStringLiteral("Wayland screen recording source picker timed out");
}

QString portalCanceledReason()
{
    return QStringLiteral("portal canceled");
}

QStringList cachedGstElements(const QString &inspectProgram, bool *ok)
{
    const QString program = gstInspectProgram(inspectProgram);
    GstInspectCache &cache = gstInspectCache();
    std::lock_guard<std::recursive_mutex> fetchLock(cache.fetchMutex);
    {
        std::lock_guard<std::mutex> lock(cache.dataMutex);
        const auto cached = cache.elements.constFind(program);
        if (cached != cache.elements.constEnd()) {
            if (ok)
                *ok = true;
            return cached.value();
        }
    }

    // A single bare gst-inspect-1.0 call lists every installed element. It
    // runs once per app run; later recordings use the cached list.
    QString output;
    if (!runGstInspect(program, {}, 15000, &output)) {
        if (ok)
            *ok = false;
        return {};
    }
    const QStringList elements = gstElementNamesFromInspect(output);
    if (ok)
        *ok = !elements.isEmpty();
    if (!elements.isEmpty()) {
        std::lock_guard<std::mutex> lock(cache.dataMutex);
        cache.elements.insert(program, elements);
    }
    return elements;
}

void invalidateGstElementCache()
{
    GstInspectCache &cache = gstInspectCache();
    std::lock_guard<std::mutex> lock(cache.dataMutex);
    cache.elements.clear();
    cache.properties.clear();
}

bool GstElementProperties::supports(const QString &element, const QString &property) const
{
    const auto it = known.constFind(element);
    return it == known.constEnd() || it.value().contains(property);
}

QStringList gstElementPropertiesFromInspect(const QString &inspectOutput)
{
    // "Element Properties:" rows look like
    //   "  keepalive-time      : Periodically send last buffer ..."
    //   "                        flags: readable, writable"
    // A property row has a two-space indent and is followed by its flags
    // line; signal and pad rows look different, so headers (which may be
    // translated) are not needed.
    static const QRegularExpression row(QStringLiteral("^  ([A-Za-z][A-Za-z0-9_-]*)\\s*:"));
    QStringList properties;
    const QStringList lines = inspectOutput.split(QLatin1Char('\n'));
    for (int i = 0; i + 1 < lines.size(); ++i) {
        const QRegularExpressionMatch match = row.match(lines.at(i));
        if (!match.hasMatch())
            continue;
        const QString next = lines.at(i + 1).trimmed();
        if (!next.startsWith(QStringLiteral("flags:")))
            continue;
        const QString name = match.captured(1);
        if (!properties.contains(name))
            properties.append(name);
    }
    return properties;
}

QStringList cachedGstElementProperties(const QString &inspectProgram, const QString &element,
                                       bool *ok)
{
    const QString program = gstInspectProgram(inspectProgram);
    const QString key = program + QLatin1Char('\n') + element;
    GstInspectCache &cache = gstInspectCache();
    std::lock_guard<std::recursive_mutex> fetchLock(cache.fetchMutex);
    {
        std::lock_guard<std::mutex> lock(cache.dataMutex);
        const auto cached = cache.properties.constFind(key);
        if (cached != cache.properties.constEnd()) {
            if (ok)
                *ok = !cached.value().isEmpty();
            return cached.value();
        }
    }
    QString output;
    const bool ran = runGstInspect(program, {element}, 10000, &output);
    const QStringList properties = ran ? gstElementPropertiesFromInspect(output) : QStringList();
    if (ok)
        *ok = !properties.isEmpty();
    // A failed lookup (missing element, timeout) is cached as "unknown" so
    // it is not retried on every recording; unknown keeps every property.
    {
        std::lock_guard<std::mutex> lock(cache.dataMutex);
        cache.properties.insert(key, properties);
    }
    return properties;
}

bool gstElementHasProperty(const QString &inspectProgram, const QString &element,
                           const QString &property)
{
    bool ok = false;
    const QStringList properties = cachedGstElementProperties(inspectProgram, element, &ok);
    return !ok || properties.contains(property);
}

QStringList portalPipelinePropertyCheckedElements()
{
    return {QStringLiteral("pipewiresrc"), QStringLiteral("videorate"), QStringLiteral("audiomixer")};
}

GstElementProperties cachedPortalPipelineProperties(const QString &inspectProgram)
{
    GstElementProperties result;
    for (const QString &element : portalPipelinePropertyCheckedElements()) {
        bool ok = false;
        const QStringList properties = cachedGstElementProperties(inspectProgram, element, &ok);
        if (ok)
            result.known.insert(element, properties);
    }
    return result;
}

void warmGstInspectCacheAsync(const QString &inspectProgram)
{
    const QString program = gstInspectProgram(inspectProgram);
    QThreadPool::globalInstance()->start([program]() {
        GstInspectCache &cache = gstInspectCache();
        // Held for the whole warm-up: a recording that starts meanwhile
        // waits for these results instead of starting gst-inspect itself.
        std::lock_guard<std::recursive_mutex> fetchLock(cache.fetchMutex);
        bool ok = false;
        const QStringList elements = cachedGstElements(program, &ok);
        if (!ok)
            return;
        for (const QString &element : portalPipelinePropertyCheckedElements()) {
            if (catalogHasElement(elements, element))
                cachedGstElementProperties(program, element);
        }
    });
}

QString discoverGstAacEncoder(const QString &inspectProgram)
{
    return preferredGstAacEncoder(cachedGstElements(inspectProgram));
}

QString gstInspectPathFor(const QString &gstLaunchPath)
{
    if (!gstLaunchPath.isEmpty()) {
        const QString sibling = QFileInfo(gstLaunchPath).dir().filePath(QStringLiteral("gst-inspect-1.0"));
        if (QFileInfo(sibling).isExecutable())
            return sibling;
    }
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("gst-inspect-1.0"));
    return onPath.isEmpty() ? QStringLiteral("gst-inspect-1.0") : onPath;
}

int pipeWireKeepaliveMs(int fps)
{
    return qMax(50, 1000 / qMax(1, fps));
}

QString portalEncoderInputFormat(const QString &encoder, bool lossless, const QSize &size)
{
    // Full chroma keeps coloured text sharp for the GIF palette; above
    // ~1920x1200 a 4:4:4 lossless encode no longer keeps up in real time.
    if (lossless && encoder == QStringLiteral("x264enc")
        && static_cast<qint64>(size.width()) * size.height() <= 1920LL * 1200)
        return QStringLiteral("Y444");
    return QStringLiteral("I420");
}

QStringList gstH264EncoderArguments(const QString &encoder, int fps, int crf,
                                    const QSize &outputSize, bool lossless)
{
    const int safeFps = qMax(1, fps);
    const qint64 pixels = static_cast<qint64>(qMax(1, outputSize.width()))
        * qMax(1, outputSize.height());
    const QString keyframeInterval = QString::number(2 * safeFps);
    const bool heavy = pixels >= 3840LL * 2160 || safeFps >= 60;
    if (encoder == QStringLiteral("vah264enc") || encoder == QStringLiteral("vah264lpenc")) {
        const int qp = hardwareH264QpForCrf(crf);
        return {
            encoder,
            QStringLiteral("rate-control=cqp"),
            QStringLiteral("qpi=%1").arg(qBound(1, qp - 2, 51)),
            QStringLiteral("qpp=%1").arg(qp),
            QStringLiteral("qpb=%1").arg(qBound(1, qp + 2, 51)),
            QStringLiteral("key-int-max=%1").arg(qMin(2 * safeFps, 1024))
        };
    }
    if (encoder == QStringLiteral("nvh264enc")) {
        // Constant-quality VBR (no bitrate cap); High profile so every
        // segment of a paused recording uses the same stream parameters.
        return {
            encoder,
            heavy ? QStringLiteral("preset=p2") : QStringLiteral("preset=p4"),
            QStringLiteral("tune=high-quality"),
            QStringLiteral("rc-mode=vbr"),
            QStringLiteral("const-quality=%1").arg(hardwareH264QpForCrf(crf)),
            QStringLiteral("bitrate=0"),
            QStringLiteral("max-bitrate=0"),
            QStringLiteral("bframes=0"),
            QStringLiteral("gop-size=%1").arg(keyframeInterval),
            QStringLiteral("!"),
            QStringLiteral("video/x-h264,profile=high")
        };
    }
    if (encoder == QStringLiteral("openh264enc")) {
        const qint64 bitsPerSecond = lossless
            ? qBound(qint64(4000000), pixels * safeFps, qint64(200000000))
            : qBound(qint64(1000000), pixels * safeFps / 10, qint64(40000000));
        return {
            encoder,
            QStringLiteral("usage-type=screen"),
            QStringLiteral("complexity=low"),
            QStringLiteral("rate-control=quality"),
            QStringLiteral("bitrate=%1").arg(bitsPerSecond),
            QStringLiteral("qp-max=%1").arg(lossless ? 12 : qBound(18, crf + 6, 51)),
            QStringLiteral("gop-size=%1").arg(keyframeInterval)
        };
    }
    if (lossless) {
        return {
            encoder,
            QStringLiteral("speed-preset=ultrafast"),
            QStringLiteral("pass=quant"),
            QStringLiteral("quantizer=0"),
            QStringLiteral("key-int-max=%1").arg(keyframeInterval)
        };
    }
    return {
        encoder,
        heavy ? QStringLiteral("speed-preset=superfast") : QStringLiteral("speed-preset=veryfast"),
        QStringLiteral("pass=qual"),
        QStringLiteral("quantizer=%1").arg(qBound(18, crf, 32)),
        QStringLiteral("rc-lookahead=10"),
        QStringLiteral("bframes=2"),
        QStringLiteral("key-int-max=%1").arg(keyframeInterval)
    };
}

QStringList hardwareGstH264Encoders()
{
    return {QStringLiteral("vah264enc"), QStringLiteral("vah264lpenc"), QStringLiteral("nvh264enc")};
}

bool isHardwareGstH264Encoder(const QString &encoder)
{
    return hardwareGstH264Encoders().contains(encoder);
}

QStringList gstH264EncoderHelperElements(const QString &encoder)
{
    if (encoder == QStringLiteral("vah264enc") || encoder == QStringLiteral("vah264lpenc"))
        return {QStringLiteral("vapostproc")};
    if (encoder == QStringLiteral("nvh264enc"))
        return {QStringLiteral("cudaupload"), QStringLiteral("cudaconvertscale")};
    return {};
}

QStringList installedHardwareGstH264Encoders(const QStringList &availableElements)
{
    QStringList installed;
    for (const QString &encoder : hardwareGstH264Encoders()) {
        bool complete = catalogHasElement(availableElements, encoder);
        for (const QString &helper : gstH264EncoderHelperElements(encoder))
            complete = complete && catalogHasElement(availableElements, helper);
        if (complete)
            installed << encoder;
    }
    return installed;
}

QStringList optionalPortalRecordingElements()
{
    QStringList elements;
    for (const QString &encoder : hardwareGstH264Encoders()) {
        elements << encoder;
        for (const QString &helper : gstH264EncoderHelperElements(encoder)) {
            if (!elements.contains(helper))
                elements << helper;
        }
    }
    return elements;
}

bool gstH264EncoderSupportsSize(const QString &encoder, const QSize &size)
{
    if (!size.isValid())
        return false;
    if (encoder == QStringLiteral("vah264enc") || encoder == QStringLiteral("vah264lpenc"))
        return size.width() >= 128 && size.height() >= 128
            && size.width() <= 4096 && size.height() <= 4096;
    if (encoder == QStringLiteral("nvh264enc"))
        return size.width() >= 160 && size.height() >= 64
            && size.width() <= 4096 && size.height() <= 4096;
    return true;
}

int hardwareH264QpForCrf(int crf)
{
    return qBound(18, crf, 32) + 2;
}

QStringList gstH264EncoderInputArguments(const QString &encoder, int fps, const QSize &outputSize,
                                         bool needsScale, bool lossless)
{
    const int safeFps = qMax(1, fps);
    const QString geometry = QStringLiteral("width=%1,height=%2,framerate=%3/1")
        .arg(outputSize.width()).arg(outputSize.height()).arg(safeFps);
    if (!lossless && (encoder == QStringLiteral("vah264enc") || encoder == QStringLiteral("vah264lpenc"))) {
        // The GPU converts (and scales) into its own NV12 surfaces.
        return {QStringLiteral("vapostproc"), QStringLiteral("!"),
                QStringLiteral("video/x-raw(memory:VAMemory),format=NV12,%1").arg(geometry)};
    }
    if (!lossless && encoder == QStringLiteral("nvh264enc")) {
        return {QStringLiteral("cudaupload"), QStringLiteral("!"),
                QStringLiteral("cudaconvertscale"), QStringLiteral("!"),
                QStringLiteral("video/x-raw(memory:CUDAMemory),format=NV12,%1").arg(geometry)};
    }
    QStringList args = {QStringLiteral("videoconvert"), QStringLiteral("!")};
    if (needsScale)
        args << QStringLiteral("videoscale") << QStringLiteral("!");
    args << QStringLiteral("video/x-raw,format=%1,%2")
                .arg(portalEncoderInputFormat(encoder, lossless, outputSize), geometry);
    return args;
}

QString selectPortalH264Encoder(const QStringList &workingHardwareEncoders,
                                const QString &softwareEncoder, bool hardwareEnabled,
                                bool lossless, const QSize &outputSize)
{
    const QString software = softwareEncoder.isEmpty() ? QStringLiteral("x264enc") : softwareEncoder;
    if (!hardwareEnabled || lossless)
        return software;
    for (const QString &encoder : hardwareGstH264Encoders()) {
        if (workingHardwareEncoders.contains(encoder)
            && gstH264EncoderSupportsSize(encoder, outputSize))
            return encoder;
    }
    return software;
}

QStringList gstH264EncoderProbeArguments(const QString &encoder)
{
    const QSize size(320, 240);
    const int fps = 30;
    // Same input chain and properties as a recording, so an unsupported
    // property or caps fails here instead of in the user's recording.
    return QStringList{
        QStringLiteral("-q"),
        QStringLiteral("videotestsrc"), QStringLiteral("num-buffers=5"), QStringLiteral("!"),
        QStringLiteral("video/x-raw,format=BGRx,width=%1,height=%2,framerate=%3/1")
            .arg(size.width()).arg(size.height()).arg(fps),
        QStringLiteral("!")}
        + gstH264EncoderInputArguments(encoder, fps, size, false, false)
        + QStringList{QStringLiteral("!")}
        + gstH264EncoderArguments(encoder, fps, 24, size, false)
        + QStringList{QStringLiteral("!"), QStringLiteral("h264parse"), QStringLiteral("!"),
                      QStringLiteral("fakesink")};
}

int gstH264EncoderProbeTimeoutMs()
{
    // CUDA and VA initialisation alone take a few seconds on a cold GPU.
    return 15000;
}

GstH264ProbeState gstH264ProbeStateForSignature(const GstH264ProbeState &stored,
                                                const QString &currentSignature)
{
    if (stored.signature != currentSignature || currentSignature.isEmpty())
        return GstH264ProbeState{currentSignature, {}, {}};
    return stored;
}

QString nextGstH264EncoderToProbe(const GstH264ProbeState &state)
{
    for (const QString &encoder : hardwareGstH264Encoders()) {
        if (state.working.contains(encoder))
            return {};
        if (state.failed.contains(encoder))
            continue;
        if (encoder == QStringLiteral("vah264lpenc")
            && !state.failed.contains(QStringLiteral("vah264enc")))
            continue;
        return encoder;
    }
    return {};
}

QString gstH264ProbeSignature(const QString &gstLaunchPath, qint64 gstLaunchMtime,
                              const QList<qint64> &registryMtimes,
                              const QString &driverVersions)
{
    QStringList parts = {QStringLiteral("v1"), gstLaunchPath, QString::number(gstLaunchMtime)};
    for (qint64 mtime : registryMtimes)
        parts << QString::number(mtime);
    parts << driverVersions.simplified();
    return parts.join(QLatin1Char('|'));
}

bool joinPortalSegmentsWithFfmpeg(bool ffmpegAvailable)
{
    return ffmpegAvailable;
}

bool shouldRetryPortalStartWithSoftwareEncoder(const QString &encoder, bool firstPipeline,
                                               bool keptAnySegment, bool expectedStop,
                                               bool reachedPlaying, qint64 runMs,
                                               bool alreadyRetried)
{
    // Device or caps errors show up while the pipeline starts or right
    // after the first frames reach the encoder.
    const bool earlyFailure = !reachedPlaying || (runMs >= 0 && runMs < 5000);
    return isHardwareGstH264Encoder(encoder) && firstPipeline && !keptAnySegment
        && !expectedStop && earlyFailure && !alreadyRetried;
}

QStringList gstErrorElementNames(const QString &log)
{
    static const QString marker = QStringLiteral("ERROR: from element ");
    QStringList names;
    for (const QString &rawLine : log.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (!line.startsWith(marker))
            continue;
        // The element path has no spaces: "/GstPipeline:pipeline0/GstX:name:".
        QString path = line.mid(marker.size()).section(QLatin1Char(' '), 0, 0);
        if (path.endsWith(QLatin1Char(':')))
            path.chop(1);
        const QString last = path.section(QLatin1Char('/'), -1);
        const QString name = last.section(QLatin1Char(':'), -1).trimmed();
        if (!name.isEmpty() && !names.contains(name))
            names.append(name);
    }
    return names;
}

PortalEncoderFailureBlame portalH264EncoderFailureBlame(const QString &log, const QString &encoder,
                                                        bool crashed)
{
    if (!isHardwareGstH264Encoder(encoder))
        return PortalEncoderFailureBlame::NotEncoder;
    QStringList suspects = gstH264EncoderHelperElements(encoder);
    suspects.prepend(encoder);
    // gst-launch names instances after their factory plus a counter.
    static const QRegularExpression counter(QStringLiteral("\\d+$"));
    const QStringList failing = gstErrorElementNames(log);
    for (const QString &name : failing) {
        QString factory = name;
        factory.remove(counter);
        if (suspects.contains(factory) || suspects.contains(name))
            return PortalEncoderFailureBlame::Encoder;
    }
    if (log.contains(QStringLiteral("erroneous pipeline")))
        return PortalEncoderFailureBlame::NotEncoder;
    if (failing.isEmpty())
        return crashed ? PortalEncoderFailureBlame::Suspected : PortalEncoderFailureBlame::NotEncoder;
    // Caps the hardware chain could not take are reported by the source
    // ("streaming stopped, reason not-negotiated"), not by the encoder.
    static const QStringList audioElements = {
        QStringLiteral("pulsesrc"), QStringLiteral("audioconvert"), QStringLiteral("audioresample"),
        QStringLiteral("volume"), QStringLiteral("audiomixer")};
    for (const QString &name : failing) {
        QString factory = name;
        factory.remove(counter);
        if (audioElements.contains(factory))
            return PortalEncoderFailureBlame::NotEncoder;
    }
    return log.contains(QStringLiteral("not-negotiated")) ? PortalEncoderFailureBlame::Suspected
                                                           : PortalEncoderFailureBlame::NotEncoder;
}

QStringList portalVideoBranchArguments(const PortalVideoPipelineOptions &options)
{
    const PortalCropGeometry &crop = options.crop;
    const int fps = qMax(1, options.fps);
    const QString encoder = options.h264Encoder.isEmpty()
        ? QStringLiteral("x264enc") : options.h264Encoder;
    QStringList args;
    args << QStringLiteral("pipewiresrc")
         << QStringLiteral("fd=%1").arg(options.pipewireFd);
    if (!options.sourcePath.isEmpty())
        args << options.sourcePath;
    // keepalive-time resends the last frame while the screen is static, so
    // the encoder keeps receiving frames; on-disconnect=eos finishes the file
    // when the user stops sharing from the desktop.
    // Each is left out when the installed pipewiresrc lacks it.
    const GstElementProperties &props = options.properties;
    const QString source = QStringLiteral("pipewiresrc");
    if (props.supports(source, QStringLiteral("do-timestamp")))
        args << QStringLiteral("do-timestamp=true");
    if (props.supports(source, QStringLiteral("keepalive-time")))
        args << QStringLiteral("keepalive-time=%1").arg(pipeWireKeepaliveMs(fps));
    if (props.supports(source, QStringLiteral("on-disconnect")))
        args << QStringLiteral("on-disconnect=eos");
    args << QStringLiteral("!")
         << QStringLiteral("queue")
         << QStringLiteral("max-size-buffers=4")
         << QStringLiteral("max-size-bytes=0")
         << QStringLiteral("max-size-time=0")
         << QStringLiteral("leaky=downstream")
         << QStringLiteral("!")
         // Constant frame rate from the caps below, before the costly
         // crop/convert. Not drop-only: the portal's keepalive resends can
         // arrive without a timestamp, and passing those on makes mp4mux
         // fail with "Could not multiplex stream" a few seconds in. The full
         // mode drops them and repeats the last frame on a static screen.
         << QStringLiteral("videorate");
    // Start the frame grid at the first frame: a late first frame (slow
    // portal or GPU encoder start) otherwise lets a burst of frames through
    // at the source rate.
    if (props.supports(QStringLiteral("videorate"), QStringLiteral("skip-to-first")))
        args << QStringLiteral("skip-to-first=true");
    args << QStringLiteral("!")
         // Right and bottom are cropped to whatever is left of the frame
         // (-1), so the frame size is never pinned: at a fractional scale the
         // compositor's frame can be a pixel off our estimate, and a pinned
         // size makes pipewiresrc fail with "no more input formats".
         << QStringLiteral("videocrop")
         << QStringLiteral("left=%1").arg(crop.left)
         << QStringLiteral("right=-1")
         << QStringLiteral("top=%1").arg(crop.top)
         << QStringLiteral("bottom=-1")
         << QStringLiteral("!")
         << QStringLiteral("video/x-raw(ANY),width=%1,height=%2")
                .arg(crop.cropSize.width()).arg(crop.cropSize.height())
         << QStringLiteral("!")
         << gstH264EncoderInputArguments(encoder, fps, crop.outputSize, crop.needsScale,
                                         options.losslessIntermediate)
         << QStringLiteral("!")
         << gstH264EncoderArguments(encoder, fps, options.crf, crop.outputSize,
                                    options.losslessIntermediate)
         << QStringLiteral("!")
         << QStringLiteral("h264parse");
    return args;
}

QStringList portalRecordingPipelineArguments(const PortalVideoPipelineOptions &options,
                                             const QString &outputPath,
                                             const QStringList &audioArguments)
{
    QStringList args;
    // Fragments every second: a gst-launch that has to be killed still
    // leaves a playable file behind.
    args << QStringLiteral("-e")
         << QStringLiteral("mp4mux")
         << QStringLiteral("name=mux")
         << QStringLiteral("fragment-duration=1000")
         << QStringLiteral("!")
         << QStringLiteral("filesink")
         << QStringLiteral("location=%1").arg(outputPath)
         // Write each fragment through at once; stdio buffering would keep
         // the first seconds out of the file if the process is killed.
         << QStringLiteral("buffer-mode=unbuffered")
         << portalVideoBranchArguments(options)
         << QStringLiteral("!")
         << QStringLiteral("queue")
         << QStringLiteral("max-size-time=3000000000")
         << QStringLiteral("max-size-buffers=0")
         << QStringLiteral("max-size-bytes=0")
         << QStringLiteral("!")
         << QStringLiteral("mux.")
         << audioArguments;
    return args;
}

int gstStopGraceMs(qint64 recordedMs)
{
    // gst-launch drains the encoder and writes the last fragment on EOS;
    // allow a second per recorded minute on top of 15 s.
    return static_cast<int>(qBound(qint64(15000), qint64(15000) + qMax<qint64>(0, recordedMs) / 60, qint64(60000)));
}

QStringList waylandRecordingAudioArguments(bool desktopEnabled, int desktopVolume,
                                           const QString &desktopDevice,
                                           bool microphoneEnabled, int microphoneVolume,
                                           const QString &microphoneDevice,
                                           const QString &aacEncoder,
                                           const GstElementProperties &properties)
{
    struct AudioSource {
        QString device;
        int volume;
    };

    QList<AudioSource> sources;
    if (desktopEnabled && desktopVolume > 0 && !desktopDevice.trimmed().isEmpty())
        sources.append({desktopDevice, qBound(0, desktopVolume, 100)});
    if (microphoneEnabled && microphoneVolume > 0 && !microphoneDevice.trimmed().isEmpty())
        sources.append({microphoneDevice, qBound(0, microphoneVolume, 100)});
    if (sources.isEmpty() || aacEncoder.trimmed().isEmpty())
        return {};

    // The video encoder holds back about half a second of frames (lookahead
    // and B-frames), so audio queues must cover that while mp4mux waits.
    const QString queueTime = QStringLiteral("max-size-time=3000000000");
    const QString stableCaps = QStringLiteral("audio/x-raw,rate=48000,channels=2");
    auto appendSource = [&stableCaps, &queueTime](QStringList &args, const AudioSource &source) {
        // pulsesrc timestamps from the audio clock; do-timestamp would
        // restamp with arrival time and add jitter.
        args << QStringLiteral("pulsesrc")
             << QStringLiteral("device=%1").arg(source.device)
             << QStringLiteral("buffer-time=500000")
             << QStringLiteral("latency-time=20000")
             << QStringLiteral("slave-method=resample")
             << QStringLiteral("!")
             << QStringLiteral("queue")
             << queueTime
             << QStringLiteral("max-size-buffers=0")
             << QStringLiteral("max-size-bytes=0")
             << QStringLiteral("!")
             << QStringLiteral("audioconvert")
             << QStringLiteral("!")
             << QStringLiteral("audioresample")
             << QStringLiteral("!")
             << stableCaps
             << QStringLiteral("!")
             << QStringLiteral("volume")
             << QStringLiteral("volume=%1").arg(
                    QString::number(source.volume / 100.0, 'f', 2));
    };
    auto appendEncoder = [&](QStringList &args) {
        args << aacEncoder
             << QStringLiteral("bitrate=160000")
             << QStringLiteral("!")
             << QStringLiteral("queue")
             << queueTime
             << QStringLiteral("max-size-buffers=0")
             << QStringLiteral("max-size-bytes=0")
             << QStringLiteral("!")
             << QStringLiteral("mux.");
    };

    QStringList args;
    if (sources.size() == 1) {
        appendSource(args, sources.first());
        args << QStringLiteral("!");
        appendEncoder(args);
        return args;
    }

    args << QStringLiteral("audiomixer")
         << QStringLiteral("name=mix");
    // GStreamer >= 1.20; older mixers simply wait for every pad.
    if (properties.supports(QStringLiteral("audiomixer"), QStringLiteral("ignore-inactive-pads")))
        args << QStringLiteral("ignore-inactive-pads=true");
    args << QStringLiteral("latency=100000000")
         << QStringLiteral("!")
         << QStringLiteral("audioconvert")
         << QStringLiteral("!")
         << QStringLiteral("audioresample")
         << QStringLiteral("!")
         << stableCaps
         << QStringLiteral("!");
    appendEncoder(args);
    for (const AudioSource &source : std::as_const(sources)) {
        appendSource(args, source);
        args << QStringLiteral("!") << QStringLiteral("mix.");
    }
    return args;
}

QString linuxDesktopAudioDevice(const QString &configuredDevice)
{
    // "@DEFAULT_SINK@.monitor" only resolves on pipewire-pulse; real
    // PulseAudio needs @DEFAULT_MONITOR@, which both understand.
    const QString device = configuredDevice.trimmed();
    if (device.isEmpty()
        || device == QStringLiteral("__wasapi__")
        || device == QStringLiteral("@DEFAULT_SINK@.monitor")
        || device.compare(QStringLiteral("default"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("@DEFAULT_MONITOR@");
    return device;
}

LinuxMicrophoneResolution resolveLinuxMicrophoneDevice(
    const QString &configuredDevice,
    const QList<QPair<QString, QString>> &discoveredDevices,
    bool discoveryOk)
{
    LinuxMicrophoneResolution resolution;
    const QString device = configuredDevice.trimmed();
    if (device.isEmpty()
        || device.compare(QStringLiteral("default"), Qt::CaseInsensitive) == 0
        || device == QStringLiteral("@DEFAULT_SOURCE@")) {
        resolution.device = QStringLiteral("@DEFAULT_SOURCE@");
        resolution.missing = discoveryOk && discoveredDevices.isEmpty();
        return resolution;
    }

    resolution.device = device;
    if (discoveryOk) {
        resolution.missing = true;
        for (const auto &entry : discoveredDevices) {
            if (entry.second.compare(device, Qt::CaseInsensitive) == 0) {
                resolution.missing = false;
                break;
            }
        }
    }
    return resolution;
}

QList<QPair<QString, QString>> linuxMicrophoneDevices(const QString &pactlSources)
{
    QList<QPair<QString, QString>> result;
    QString name;
    QString description;
    QString monitor;
    auto flush = [&]() {
        if (!name.isEmpty() && !name.endsWith(QStringLiteral(".monitor"), Qt::CaseInsensitive)
            && (monitor.isEmpty() || monitor == QStringLiteral("n/a"))) {
            QString label = description.trimmed();
            if (label.isEmpty() || label == QStringLiteral("(null)")) label = name;
            result.append(qMakePair(label, name));
        }
        name.clear(); description.clear(); monitor.clear();
    };
    const QStringList lines = pactlSources.split('\n');
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("Source #"))) { flush(); continue; }
        if (trimmed.startsWith(QStringLiteral("Name:"))) name = trimmed.mid(5).trimmed();
        else if (trimmed.startsWith(QStringLiteral("Description:"))) description = trimmed.mid(12).trimmed();
        else if (trimmed.startsWith(QStringLiteral("Monitor of Sink:"))) monitor = trimmed.mid(16).trimmed();
        else if (trimmed.startsWith(QStringLiteral("Monitor of Source:"))) monitor = trimmed.mid(18).trimmed();
    }
    flush();
    return result;
}

QList<QPair<QString, QString>> discoverLinuxMicrophoneDevices(bool *ok)
{
    if (ok)
        *ok = false;
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    QProcess pactl;
    // pactl output labels ("Name:", "Monitor of Sink:") may be translated;
    // LANGUAGE switches the messages only and keeps UTF-8 descriptions.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LANGUAGE"), QStringLiteral("en"));
    pactl.setProcessEnvironment(env);
    pactl.start(QStringLiteral("pactl"), {QStringLiteral("list"), QStringLiteral("sources")});
    if (!pactl.waitForStarted(2000)) return {};
    if (!pactl.waitForFinished(2000)) {
        pactl.kill();
        pactl.waitForFinished(1000);
        return {};
    }
    if (pactl.exitStatus() != QProcess::NormalExit || pactl.exitCode() != 0) return {};
    if (ok)
        *ok = true;
    return linuxMicrophoneDevices(QString::fromLocal8Bit(pactl.readAllStandardOutput()));
#else
    return {};
#endif
}
