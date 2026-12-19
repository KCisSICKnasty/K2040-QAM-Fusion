#pragma once
#include <string>
#include <string_view>
#include <utility>

namespace k2040
{
    void RegisterFusionInput();
    void SyncFusionBinding(std::string_view keyboard, std::string_view controller);
    std::pair<std::string,std::string> FusionBindingValues();
    bool FusionOpenerDownInMenu();
    bool FusionOpenerPressedInMenu();
    int FusionImGuiKeyForVirtualKey(unsigned vk);
    std::string GetControllerShortcutForFusion();
}
