#pragma once
#include "QuickMenuRenderer.h"
namespace k2040::fusion_qam {
    void DrawCircularMenu(Presentation mode, const EcoWeaponMenu& menu, bool cheat,
        std::optional<std::uint32_t>& category, HorizontalCursor& cursor,
        const SelectAttachment& select);
}
