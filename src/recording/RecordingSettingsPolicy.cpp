#include "RecordingSettingsPolicy.h"

#include <QSettings>

int gifRecordingFpsLimit()
{
    return 30;
}

int videoRecordingFpsLimit()
{
    return 60;
}

bool initialAudioEnabled(bool hasExplicitSetting,
                         bool explicitEnabled,
                         bool hasLegacyMode,
                         const QString &legacyMode,
                         RecordingAudioSource source)
{
    if (hasExplicitSetting)
        return explicitEnabled;
    // New users record desktop audio only: an always-on microphone would
    // capture room noise and private conversations without being asked for.
    if (!hasLegacyMode)
        return source == RecordingAudioSource::Desktop;

    const QString normalizedMode = legacyMode.trimmed().toLower();
    if (normalizedMode == QStringLiteral("both"))
        return true;
    if (source == RecordingAudioSource::Desktop)
        return normalizedMode == QStringLiteral("desktop");
    return normalizedMode == QStringLiteral("microphone");
}

bool loadRecordingAudioEnabled(QSettings &settings, RecordingAudioSource source)
{
    const QString key = source == RecordingAudioSource::Desktop
        ? QStringLiteral("videoDesktopAudioEnabled")
        : QStringLiteral("videoMicrophoneEnabled");
    const bool hasExplicitSetting = settings.contains(key);
    const bool enabled = initialAudioEnabled(
        hasExplicitSetting,
        settings.value(key, false).toBool(),
        settings.contains(QStringLiteral("videoAudioMode")),
        settings.value(QStringLiteral("videoAudioMode")).toString(),
        source);
    if (!hasExplicitSetting)
        settings.setValue(key, enabled);
    return enabled;
}

bool shouldDiscoverAudioDevices(bool microphoneEnabled,
                                const QString &microphoneDevice)
{
    // A named microphone is checked as well: it may have been unplugged
    // since it was picked, and recording from a missing source fails.
    Q_UNUSED(microphoneDevice);
    return microphoneEnabled;
}

namespace {
const char *const GifPresetKey = "gifQualityPreset";
const char *const VideoPresetKey = "videoQualityPreset";
}

QList<RecordingQualityPreset> selectableRecordingQualityPresets()
{
    return {RecordingQualityPreset::Small, RecordingQualityPreset::Balanced,
            RecordingQualityPreset::High};
}

GifQualityValues gifQualityValues(RecordingQualityPreset preset)
{
    switch (preset) {
    case RecordingQualityPreset::Small:
        return {720, 10};
    case RecordingQualityPreset::High:
        return {1920, 15};
    case RecordingQualityPreset::Balanced:
    case RecordingQualityPreset::Custom:
        break;
    }
    return {1280, 12};
}

VideoQualityValues videoQualityValues(RecordingQualityPreset preset)
{
    switch (preset) {
    case RecordingQualityPreset::Small:
        return {30, 30};
    case RecordingQualityPreset::High:
        return {20, 30};
    case RecordingQualityPreset::Balanced:
    case RecordingQualityPreset::Custom:
        break;
    }
    return {24, 30};
}

RecordingQualityPreset gifQualityPresetFor(int maxSide, int fps)
{
    for (RecordingQualityPreset preset : selectableRecordingQualityPresets()) {
        const GifQualityValues values = gifQualityValues(preset);
        if (values.maxSide == maxSide && values.fps == fps)
            return preset;
    }
    return RecordingQualityPreset::Custom;
}

RecordingQualityPreset videoQualityPresetFor(int crf, int fps)
{
    for (RecordingQualityPreset preset : selectableRecordingQualityPresets()) {
        const VideoQualityValues values = videoQualityValues(preset);
        if (values.crf == crf && values.fps == fps)
            return preset;
    }
    return RecordingQualityPreset::Custom;
}

QString recordingQualityPresetKey(RecordingQualityPreset preset)
{
    switch (preset) {
    case RecordingQualityPreset::Small:
        return QStringLiteral("small");
    case RecordingQualityPreset::Balanced:
        return QStringLiteral("balanced");
    case RecordingQualityPreset::High:
        return QStringLiteral("high");
    case RecordingQualityPreset::Custom:
        break;
    }
    return QStringLiteral("custom");
}

RecordingQualityPreset recordingQualityPresetFromKey(const QString &key)
{
    const QString normalized = key.trimmed().toLower();
    for (RecordingQualityPreset preset : selectableRecordingQualityPresets()) {
        if (normalized == recordingQualityPresetKey(preset))
            return preset;
    }
    return RecordingQualityPreset::Custom;
}

namespace {
bool storedPresetIsCustom(QSettings &settings, const char *key)
{
    return settings.contains(QLatin1String(key))
        && recordingQualityPresetFromKey(settings.value(QLatin1String(key)).toString())
               == RecordingQualityPreset::Custom;
}
}

RecordingQualityPreset loadGifQualityPreset(QSettings &settings)
{
    if (storedPresetIsCustom(settings, GifPresetKey))
        return RecordingQualityPreset::Custom;
    const int maxSide = settings.value(QStringLiteral("recordingMaxSide"), DefaultGifMaxSide).toInt();
    int fps = settings.value(QStringLiteral("recordingFps"), DefaultGifFps).toInt();
    if (!settings.contains(QLatin1String(GifPresetKey)) && settings.contains(QStringLiteral("recordingFps"))
        && fps == LegacyDefaultGifFps && maxSide == DefaultGifMaxSide) {
        settings.setValue(QLatin1String(GifPresetKey), recordingQualityPresetKey(RecordingQualityPreset::Balanced));
        settings.setValue("recordingFps", DefaultGifFps);
        return RecordingQualityPreset::Balanced;
    }
    return gifQualityPresetFor(maxSide, fps);
}

RecordingQualityPreset loadVideoQualityPreset(QSettings &settings)
{
    if (storedPresetIsCustom(settings, VideoPresetKey))
        return RecordingQualityPreset::Custom;
    const int crf = settings.value(QStringLiteral("videoRecordingCrf"), DefaultVideoCrf).toInt();
    const int fps = settings.value(QStringLiteral("videoRecordingFps"), DefaultVideoFps).toInt();
    if (!settings.contains(QLatin1String(VideoPresetKey))
        && (settings.contains(QStringLiteral("videoRecordingCrf"))
            || settings.contains(QStringLiteral("videoRecordingFps")))
        && crf == DefaultVideoCrf && fps > 0 && fps <= DefaultVideoFps) {
        settings.setValue(QLatin1String(VideoPresetKey), recordingQualityPresetKey(RecordingQualityPreset::Balanced));
        settings.setValue("videoRecordingFps", DefaultVideoFps);
        settings.setValue("videoRecordingCrf", DefaultVideoCrf);
        return RecordingQualityPreset::Balanced;
    }
    return videoQualityPresetFor(crf, fps);
}

QList<int> gifMaxSideChoices()
{
    return {480, 640, 720, 960, 1280, 1600, 1920};
}

int videoQualitySliderValue(int crf)
{
    return MinVideoCrf + MaxVideoCrf - qBound(MinVideoCrf, crf, MaxVideoCrf);
}

int videoCrfFromQualitySlider(int sliderValue)
{
    return MinVideoCrf + MaxVideoCrf - qBound(MinVideoCrf, sliderValue, MaxVideoCrf);
}

std::optional<GifQualityValues> savedCustomGif(const QSettings &settings)
{
    const int side = settings.value("customGif/maxSide").toInt();
    const int fps = settings.value("customGif/fps").toInt();
    if (side < MinGifMaxSide || side > MaxGifMaxSide || fps < 1 || fps > gifRecordingFpsLimit())
        return std::nullopt;
    return GifQualityValues{side, fps};
}

std::optional<VideoQualityValues> savedCustomVideo(const QSettings &settings)
{
    const int crf = settings.value("customVideo/crf").toInt();
    const int fps = settings.value("customVideo/fps").toInt();
    if (crf < MinVideoCrf || crf > MaxVideoCrf || fps < 1 || fps > videoRecordingFpsLimit())
        return std::nullopt;
    return VideoQualityValues{crf, fps};
}

void rememberCustomGif(QSettings &settings, GifQualityValues values)
{
    settings.setValue("customGif/maxSide", values.maxSide);
    settings.setValue("customGif/fps", values.fps);
}

void rememberCustomVideo(QSettings &settings, VideoQualityValues values)
{
    settings.setValue("customVideo/crf", values.crf);
    settings.setValue("customVideo/fps", values.fps);
}

void applyGifQualityPreset(QSettings &settings, RecordingQualityPreset preset)
{
    const bool custom = loadGifQualityPreset(settings) == RecordingQualityPreset::Custom;
    const GifQualityValues current{settings.value("recordingMaxSide", DefaultGifMaxSide).toInt(),
                                   settings.value("recordingFps", DefaultGifFps).toInt()};
    if (custom)
        rememberCustomGif(settings, current);
    const auto values = preset == RecordingQualityPreset::Custom
        ? savedCustomGif(settings).value_or(current) : gifQualityValues(preset);
    settings.setValue(QLatin1String(GifPresetKey), recordingQualityPresetKey(preset));
    settings.setValue("recordingMaxSide", values.maxSide);
    settings.setValue("recordingFps", values.fps);
}

void applyVideoQualityPreset(QSettings &settings, RecordingQualityPreset preset)
{
    const bool custom = loadVideoQualityPreset(settings) == RecordingQualityPreset::Custom;
    const VideoQualityValues current{settings.value("videoRecordingCrf", DefaultVideoCrf).toInt(),
                                     settings.value("videoRecordingFps", DefaultVideoFps).toInt()};
    if (custom)
        rememberCustomVideo(settings, current);
    const auto values = preset == RecordingQualityPreset::Custom
        ? savedCustomVideo(settings).value_or(current) : videoQualityValues(preset);
    settings.setValue(QLatin1String(VideoPresetKey), recordingQualityPresetKey(preset));
    settings.setValue("videoRecordingCrf", values.crf);
    settings.setValue("videoRecordingFps", values.fps);
}

EffectiveRecordingAudio effectiveRecordingAudio(bool desktopEnabled, int desktopVolume,
                                                bool desktopInputResolved,
                                                bool microphoneEnabled, int microphoneVolume,
                                                bool microphoneInputResolved,
                                                bool audioEncoderAvailable)
{
    EffectiveRecordingAudio audio;
    audio.desktop = audioEncoderAvailable && desktopEnabled && desktopVolume > 0 && desktopInputResolved;
    audio.microphone = audioEncoderAvailable && microphoneEnabled && microphoneVolume > 0
        && microphoneInputResolved;
    return audio;
}
