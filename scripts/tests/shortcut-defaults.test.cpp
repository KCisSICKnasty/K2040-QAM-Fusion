#include "Settings.h"
#include "UserSettings.h"
#include "GameplayKeybindPolicy.h"
#include <cassert>
int main() {
    const k2040::Settings ini;
    const k2040::QuickMenuPreferences prefs;
#ifdef K2040_QAM_FUSION
    assert(k2040::gameplay_keys::QuickFallback("Shift+K") == "Mouse4");
    assert(k2040::gameplay_keys::BuilderFallback("Ctrl+Shift+K") == "Unbound");
    assert(k2040::gameplay_keys::QuickFallback("Shift+Mouse4") == "Shift+Mouse4");
    assert(k2040::gameplay_keys::QuickFallback("Mouse3") == "Mouse3");
    assert(ini.openMenuHotkey == "Mouse4");
    assert(ini.openMenuBuilderHotkey == "Unbound");
    assert(k2040::gameplay_keys::ToKeycode(prefs.quickMenuHotkey) == std::make_pair(259u, 0u));
#else
    assert(k2040::gameplay_keys::QuickFallback("Shift+K") == "Shift+K");
    assert(ini.openMenuHotkey == "Shift+K");
    assert(ini.openMenuBuilderHotkey == "Ctrl+Shift+K");
#endif
    assert(prefs.quickMenuHotkey == ini.openMenuHotkey);
    assert(prefs.menuBuilderHotkey == ini.openMenuBuilderHotkey);
}
