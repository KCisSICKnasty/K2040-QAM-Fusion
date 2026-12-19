#pragma once

#include "GameplayShortcutDefaults.h"

#include <filesystem>
#include <string>

namespace k2040
{
    struct Settings
    {
        std::string openMenuHotkey = gameplay_keys::kQuickDefault;
#ifndef K2040_QAM_FUSION
        std::string openMenuBuilderHotkey = gameplay_keys::kBuilderDefault;
#endif

#ifndef K2040_QAM_FUSION
        bool useGameUIColor = true;
#endif
        float scale = 1.0f;
        float positionX = 0.5f;
        float positionY = 0.5f;
#ifndef K2040_QAM_FUSION
        bool showControlHints = false;
#endif
        bool hideBracketedText = false;

        bool closeAfterApply = false;
#ifndef K2040_QAM_FUSION
        // Legacy Prisma AE-only fallback.
        bool aeAutoReequipAfterApply = false;
#endif

        bool hideInvalidOptions = true;
        std::string menuSource = "Auto";
        bool autoInstallProviderIfSafe = false;
        bool removeDependentChildrenFirst = true;
        bool allowNoLooseModOptions = true;

    };

    Settings LoadSettings();
    const Settings& GetSettings();
    void ReloadSettings();

    std::filesystem::path GetIniPath();
}
