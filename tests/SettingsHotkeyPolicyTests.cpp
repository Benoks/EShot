#include "core/HotkeyTransaction.h"
#include <QtTest>
#include "ui/SettingsHotkeyPolicy.h"
#include "core/PlatformHotkey.h"

class SettingsHotkeyPolicyTests : public QObject {
    Q_OBJECT
private slots:
    void overlayUsesOneCombinationAndIgnoresDisabledActions()
    {
        const QKeySequence copy("Ctrl+C");
        const QKeySequence multi("Ctrl+K, Ctrl+C");
        QVERIFY(validOverlayShortcut({}));
        QVERIFY(validOverlayShortcut(copy));
        QVERIFY(!validOverlayShortcut(multi));
        QVERIFY(!validOverlayShortcut(QKeySequence(Qt::Key_Shift)));
        QVERIFY(!validOverlayShortcut(QKeySequence("not a valid shortcut")));
        const auto duplicates = overlayShortcutConflicts(
            {copy, QKeySequence("C"), {}, multi, QKeySequence("Ctrl+c"), {}, multi});
        QCOMPARE(duplicates.size(), 2);
        QCOMPARE(duplicates.value(0, -1), 4);
        QCOMPARE(duplicates.value(4, -1), 0);
    }

    void swapsAndRollsBackHotkeysAcrossGroups()
    {
        const QHash<int, UINT> initial{{1, 'A'}, {9, 'B'}, {10, 'C'}};
        auto active = initial;
        const auto apply = [&](const QList<HotkeyBinding> &changes) {
            const auto before = active;
            return replaceHotkeys(changes, [&](int id) { active.remove(id); },
                [&](HotkeyBinding b) {
                    if (b.virtualKey == 'Z' || active.values().contains(b.virtualKey))
                        return false;
                    active.insert(b.id, b.virtualKey);
                    return true;
                }, [&]() { QVERIFY(active.isEmpty()); active = before; });
        };
        QCOMPARE(apply({{9, 0, 'C'}, {10, 0, 'B'}}).id, 0);
        QCOMPARE(active.value(9), UINT('C'));
        QCOMPARE(apply({{1, 0, 'B'}, {9, 0, 'A'}, {10, 0, 'C'}}).id, 0);
        const auto rotated = active;
        QCOMPARE(apply({{1, 0, 'A'}, {9, 0, 'Z'}, {10, 0, 'B'}}).id, 9);
        QCOMPARE(active, rotated);
    }

    void windowsRecordingDefaultsAvoidAltGr()
    {
        for (RecordingHotkeyAction action : {RecordingHotkeyAction::Pause, RecordingHotkeyAction::Stop,
                                             RecordingHotkeyAction::Cancel}) {
            const SettingsHotkeyDefinition hotkey = defaultRecordingHotkey(action, true);
            // Ctrl+Alt is AltGr on Windows.
            QVERIFY(!((hotkey.modifiers & MOD_CONTROL) && (hotkey.modifiers & MOD_ALT)));
            QCOMPARE(hotkey.modifiers, quint32(MOD_CONTROL | MOD_SHIFT));
        }
        QCOMPARE(defaultRecordingHotkey(RecordingHotkeyAction::Pause, true).virtualKey, quint32(VK_F9));
        QCOMPARE(defaultRecordingHotkey(RecordingHotkeyAction::Stop, true).virtualKey, quint32(VK_F10));
        QCOMPARE(defaultRecordingHotkey(RecordingHotkeyAction::Cancel, true).virtualKey, quint32(VK_F11));
    }

    void linuxRecordingDefaultsAreUnchanged()
    {
        const quint32 ctrlAlt = MOD_CONTROL | MOD_ALT;
        QCOMPARE(defaultRecordingHotkey(RecordingHotkeyAction::Pause, false).modifiers, ctrlAlt);
        QCOMPARE(defaultRecordingHotkey(RecordingHotkeyAction::Pause, false).virtualKey, quint32('P'));
        QCOMPARE(defaultRecordingHotkey(RecordingHotkeyAction::Stop, false).virtualKey, quint32('S'));
        QCOMPARE(defaultRecordingHotkey(RecordingHotkeyAction::Cancel, false).virtualKey, quint32('X'));
    }

    void recordingDefaultsDoNotConflict()
    {
        for (bool windows : {true, false}) {
            const QList<SettingsHotkeyEntry> entries {
                {1, {0, VK_SNAPSHOT}},
                {2, defaultRecordingHotkey(RecordingHotkeyAction::Pause, windows)},
                {3, defaultRecordingHotkey(RecordingHotkeyAction::Stop, windows)},
                {4, defaultRecordingHotkey(RecordingHotkeyAction::Cancel, windows)},
                {8, {MOD_SHIFT, VK_SNAPSHOT}},
            };
            QVERIFY(settingsHotkeyConflicts(entries).isEmpty());
        }
    }

    void recordingHotkeySettingKeysAreStable()
    {
        QCOMPARE(QString::fromLatin1(recordingHotkeyModifiersKey(RecordingHotkeyAction::Pause)),
                 QStringLiteral("recordingPauseHotkeyModifiers"));
        QCOMPARE(QString::fromLatin1(recordingHotkeyVirtualKeyKey(RecordingHotkeyAction::Stop)),
                 QStringLiteral("recordingStopHotkeyVKey"));
        QCOMPARE(QString::fromLatin1(recordingHotkeyVirtualKeyKey(RecordingHotkeyAction::Cancel)),
                 QStringLiteral("recordingCancelHotkeyVKey"));
    }

    void recordingHotkeysAreOnDemandExceptWithThePortal()
    {
        QVERIFY(recordingHotkeysRegisteredOnDemand(false));
        QVERIFY(!recordingHotkeysRegisteredOnDemand(true));
    }

    void unchangedHotkeyDoesNotNeedReregistration()
    {
        const SettingsHotkeyDefinition saved { 3, 44 };
        QVERIFY(!settingsHotkeyChanged(saved, saved));
    }

    void changedHotkeyNeedsReregistration()
    {
        const SettingsHotkeyDefinition saved { 3, 44 };
        QVERIFY(settingsHotkeyChanged({ 3, 45 }, saved));
        QVERIFY(settingsHotkeyChanged({ 2, 44 }, saved));
    }

    void distinctHotkeysDoNotConflict()
    {
        const QList<SettingsHotkeyEntry> entries {
            { 1, { 0, 44 } },
            { 2, { 3, 'P' } },
            { 3, { 3, 'S' } },
            { 4, { 4, 44 } },
        };
        QVERIFY(settingsHotkeyConflicts(entries).isEmpty());
    }

    void sameHotkeyMarksBothEntries()
    {
        const QList<SettingsHotkeyEntry> entries {
            { 1, { 0, 44 } },
            { 2, { 3, 'P' } },
            { 6, { 3, 'P' } },
        };
        const QHash<int, int> conflicts = settingsHotkeyConflicts(entries);
        QCOMPARE(conflicts.size(), 2);
        QCOMPARE(conflicts.value(2), 6);
        QCOMPARE(conflicts.value(6), 2);
        QVERIFY(!conflicts.contains(1));
    }

    void threeWayConflictPointsAtFirstOtherEntry()
    {
        const QList<SettingsHotkeyEntry> entries {
            { 1, { 2, 'A' } },
            { 5, { 2, 'A' } },
            { 7, { 2, 'A' } },
        };
        const QHash<int, int> conflicts = settingsHotkeyConflicts(entries);
        QCOMPARE(conflicts.size(), 3);
        QCOMPARE(conflicts.value(1), 5);
        QCOMPARE(conflicts.value(5), 1);
        QCOMPARE(conflicts.value(7), 1);
    }

    void disabledHotkeysNeverConflict()
    {
        const QList<SettingsHotkeyEntry> entries {
            { 5, { 0, 0 } },
            { 6, { 0, 0 } },
            { 7, { 2, 0 } },
        };
        QVERIFY(settingsHotkeyConflicts(entries).isEmpty());
    }

    void sameKeyWithDifferentModifiersDoesNotConflict()
    {
        const QList<SettingsHotkeyEntry> entries {
            { 1, { 0, 44 } },
            { 8, { 4, 44 } },
        };
        QVERIFY(settingsHotkeyConflicts(entries).isEmpty());
    }
};

QTEST_APPLESS_MAIN(SettingsHotkeyPolicyTests)
#include "SettingsHotkeyPolicyTests.moc"
