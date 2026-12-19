#pragma once
#include "QuickMenuLayoutPolicy.h"
#include <functional>

namespace k2040::fusion_qam {
    using SelectAttachment = std::function<void(std::uint32_t, std::uint32_t)>;
    // Pure presentation adapter. Does not read engine state, save settings,
    // or mutate a weapon. The bridge owns focus, snapshot and transaction gates.
    void DrawQuickMenuLayout(Presentation presentation, const EcoWeaponMenu& menu,
        bool cheat, std::optional<std::uint32_t>& category, HorizontalCursor& cursor,
        const SelectAttachment& select);
}
