#pragma once
#include <array>
#include <string_view>
#include <algorithm>
namespace k2040::fusion_qam {
    // Passive engine menus can carry input-related flags even during
    // normal gameplay. Do not equate their presence with a modal.
    // Reference: Fusion Map MapMenuPolicy and Fusion HUD HealHotkey,
    // reviewed for passive-menu exclusions, not copied implementations.
    inline constexpr bool BlocksGameplay(std::string_view name, bool claimsInput) {
        if (name == "HUDMenu" || name == "ButtonBarMenu" || name == "CursorMenu") return false;
        constexpr std::array<std::string_view, 21> explicitMenus{
            "PipboyMenu", "ContainerMenu", "BarterMenu", "ExamineMenu", "WorkshopMenu",
            "DialogueMenu", "VATSMenu", "LooksMenu", "BookMenu", "TerminalMenu",
            "CookingMenu", "LevelUpMenu", "PauseMenu", "SPECIALMenu", "FavoritesMenu",
            "Console", "MessageBoxMenu", "FUSIONUI_CursorMenu", "FUSIONUI_PauseCursorMenu",
            "LoadingMenu", "MainMenu"};
        return claimsInput || std::find(explicitMenus.begin(), explicitMenus.end(), name) != explicitMenus.end();
    }
}
