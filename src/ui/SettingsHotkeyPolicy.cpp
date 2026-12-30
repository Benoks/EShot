#include "SettingsHotkeyPolicy.h"

#include "core/PlatformHotkey.h"

bool settingsHotkeyChanged(const SettingsHotkeyDefinition &proposed,
                           const SettingsHotkeyDefinition &saved)
{
    return proposed.modifiers != saved.modifiers || proposed.virtualKey != saved.virtualKey;
}

QHash<int, int> settingsHotkeyConflicts(const QList<SettingsHotkeyEntry> &entries)
{
    QHash<int, int> conflicts;
    for (const SettingsHotkeyEntry &entry : entries) {
        if (entry.hotkey.virtualKey == 0)
            continue;
        for (const SettingsHotkeyEntry &other : entries) {
            if (other.id != entry.id
                && !settingsHotkeyChanged(entry.hotkey, other.hotkey)) {
                conflicts.insert(entry.id, other.id);
                break;
            }
        }
    }
    return conflicts;
}

bool validOverlayShortcut(const QKeySequence &seq)
{
    if (seq.isEmpty())
        return true; // Explicitly disabled.
    if (seq.count() != 1)
        return false;
    const auto key = seq[0].key();
    return key != Qt::Key_unknown && key != Qt::Key_Control && key != Qt::Key_Shift
        && key != Qt::Key_Alt && key != Qt::Key_Meta
        && !(seq[0].keyboardModifiers() & (Qt::KeypadModifier | Qt::GroupSwitchModifier));
}

QHash<int, int> overlayShortcutConflicts(const QList<QKeySequence> &shortcuts)
{
    QList<SettingsHotkeyEntry> entries;
    for (int i = 0; i < shortcuts.size(); ++i) {
        const auto &seq = shortcuts[i];
        if (!seq.isEmpty() && validOverlayShortcut(seq)) {
            const auto chord = seq[0];
            entries.append(SettingsHotkeyEntry{i, {quint32(chord.keyboardModifiers()), quint32(chord.key())}});
        }
    }
    return settingsHotkeyConflicts(entries);
}

SettingsHotkeyDefinition defaultRecordingHotkey(RecordingHotkeyAction action, bool windows)
{
    if (windows) {
        const quint32 modifiers = MOD_CONTROL | MOD_SHIFT;
        switch (action) {
        case RecordingHotkeyAction::Pause:
            return {modifiers, VK_F9};
        case RecordingHotkeyAction::Stop:
            return {modifiers, VK_F10};
        case RecordingHotkeyAction::Cancel:
            return {modifiers, VK_F11};
        }
    }
    const quint32 modifiers = MOD_CONTROL | MOD_ALT;
    switch (action) {
    case RecordingHotkeyAction::Pause:
        return {modifiers, 'P'};
    case RecordingHotkeyAction::Stop:
        return {modifiers, 'S'};
    case RecordingHotkeyAction::Cancel:
        break;
    }
    return {modifiers, 'X'};
}

SettingsHotkeyDefinition platformDefaultRecordingHotkey(RecordingHotkeyAction action)
{
#ifdef Q_OS_WIN
    return defaultRecordingHotkey(action, true);
#else
    return defaultRecordingHotkey(action, false);
#endif
}

const char *recordingHotkeyModifiersKey(RecordingHotkeyAction action)
{
    switch (action) {
    case RecordingHotkeyAction::Pause:
        return "recordingPauseHotkeyModifiers";
    case RecordingHotkeyAction::Stop:
        return "recordingStopHotkeyModifiers";
    case RecordingHotkeyAction::Cancel:
        break;
    }
    return "recordingCancelHotkeyModifiers";
}

const char *recordingHotkeyVirtualKeyKey(RecordingHotkeyAction action)
{
    switch (action) {
    case RecordingHotkeyAction::Pause:
        return "recordingPauseHotkeyVKey";
    case RecordingHotkeyAction::Stop:
        return "recordingStopHotkeyVKey";
    case RecordingHotkeyAction::Cancel:
        break;
    }
    return "recordingCancelHotkeyVKey";
}

bool recordingHotkeysRegisteredOnDemand(bool portalShortcutBackend)
{
    return !portalShortcutBackend;
}
