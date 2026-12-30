#pragma once

#include "PlatformHotkey.h"
#include <QList>

struct HotkeyBinding {
    int id = 0;
    UINT modifiers = 0;
    UINT virtualKey = 0;
};

// Release all affected keys before claiming any new one. Otherwise a swap
// conflicts with its own second key. Return the first rejected binding.
template<class Release, class Claim, class Restore>
HotkeyBinding replaceHotkeys(const QList<HotkeyBinding> &changes,
                             Release release, Claim claim, Restore restore)
{
    for (const auto &binding : changes)
        release(binding.id);
    QList<int> claimed;
    for (const auto &binding : changes) {
        if (!claim(binding)) {
            for (int id : claimed)
                release(id);
            restore();
            return binding;
        }
        claimed.append(binding.id);
    }
    return {};
}
