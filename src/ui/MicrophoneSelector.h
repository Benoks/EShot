#pragma once

#include "core/ComponentPaths.h"
#include "core/TranslationManager.h"
#include "recording/AudioDevices.h"

#include <functional>
#include <QComboBox>
#include <QSignalBlocker>

// Keep an unplugged or not-yet-enumerated device selected. A delayed
// refresh must also respect any choice made while the scan was running.
namespace MicrophoneSelector {

inline void select(QComboBox *combo, const QString &id)
{
    const QSignalBlocker blocker(combo);
    const QString selected = id.isEmpty() ? QStringLiteral("default") : id;
    int index = combo->findData(selected);
    if (index < 0) {
        combo->addItem(TranslationManager::tr("recMicDeviceNotConnected").arg(selected), selected);
        index = combo->count() - 1;
    }
    combo->setCurrentIndex(index);
}

inline void populate(QComboBox *combo, const MicrophoneList &devices, const QString &id)
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    combo->addItem(TranslationManager::tr("defaultAudioDevice"), QStringLiteral("default"));
    for (const auto &device : devices) {
        if (combo->findData(device.second) < 0)
            combo->addItem(device.first, device.second);
    }
    select(combo, id);
}

inline void refresh(QComboBox *combo, const QString &selected, std::function<void()> onUpdated = {})
{
    if (combo->count() == 0)
        populate(combo, {}, selected);
    else
        select(combo, selected);
    requestMicrophoneDevices(ComponentPaths::ffmpegPath(), combo, [combo, onUpdated](const MicrophoneList &devices) {
        populate(combo, devices, combo->currentData().toString());
        if (onUpdated)
            onUpdated();
    });
}

} // namespace MicrophoneSelector
