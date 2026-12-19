#include "FusionInput.h"
#include "FusionQamBridge.h"
#include "ControllerShortcuts.h"
#include "GameplayKeybindPolicy.h"
#include "FusionInputModifierPolicy.h"
#include "Logger.h"

#include <RE/Fallout.h>
#include <fusionframework/InputHandlers.h>
#include <fusionui/Keybindings.h>
#include <Windows.h>
#include <imgui.h>
#include <atomic>
#include <array>
#include <mutex>
#include <string>
#include <vector>

namespace k2040
{
    namespace
    {
        struct Binding {
            unsigned key{}, vk{}, modifiers{}, primary{};
            std::string keyboard = "Unbound", pad = "None";
        };
        std::mutex inputMutex;
        input_modifiers::ModifierState eventModifiers;
        Binding binding;
        constexpr std::array<std::pair<std::string_view, unsigned>, 16> buttons{{
            {"A",0x1000},{"B",0x2000},{"X",0x4000},{"Y",0x8000},{"LB",0x100},{"RB",0x200},
            {"LT",9},{"RT",10},{"Back",0x20},{"Start",0x10},{"LS",0x40},{"RS",0x80},
            {"DUp",1},{"DDown",2},{"DLeft",4},{"DRight",8}
        }};
        unsigned PadCode(std::string_view name) {
            for (const auto& [label,code] : buttons) if (name == label) return code;
            return 0;
        }
        unsigned AsyncModifiers() {
            // Reconcile on the shortcut press so missed modifier events cannot stale the chord.
            return ((GetAsyncKeyState(VK_SHIFT)&0x8000)?1u:0u) |
                ((GetAsyncKeyState(VK_CONTROL)&0x8000)?2u:0u) |
                ((GetAsyncKeyState(VK_MENU)&0x8000)?4u:0u);
        }
        class Opener final : public RE::BSInputEventUser {
        public:
            bool ShouldHandleEvent(const RE::InputEvent* event) override {
                return event && event->eventType == RE::INPUT_EVENT_TYPE::kButton;
            }
            void OnButtonEvent(const RE::ButtonEvent* event) override {
                if (!event) return;
                const auto device = event->device.get();
                const auto code = static_cast<unsigned>(event->idCode);
                const bool justPressed = event->QJustPressed();
                const bool modifierEvent = device == RE::INPUT_DEVICE::kKeyboard &&
                    input_modifiers::ModifierBit(code) != 0;
                if (!justPressed && !modifierEvent) return;
                const bool handledStop = event->handled ==
                    RE::InputEvent::HANDLED_RESULT::kStop;
                bool matched = false;
#ifdef K2040_QAM_MODERN_OWNER_QA
                bool targetKey = false;
                bool relevantModifier = false;
#endif
                unsigned modifierSnapshot = 0;
                {
                    std::lock_guard lock(inputMutex);
                    if (modifierEvent)
                        eventModifiers.Update(code,event->value!=0.0F);
#ifdef K2040_QAM_MODERN_OWNER_QA
                    targetKey=device==RE::INPUT_DEVICE::kKeyboard&&code==binding.vk;
                    relevantModifier=device==RE::INPUT_DEVICE::kKeyboard&&
                        input_modifiers::Relevant(code,binding.modifiers);
#endif
                    modifierSnapshot = eventModifiers.Current();
                    if (justPressed && !event->disabled && !handledStop) {
                        const unsigned macro = device == RE::INPUT_DEVICE::kMouse && code < 8 ? 256 + code :
                            device == RE::INPUT_DEVICE::kKeyboard ? code : 0;
                        // Native events carry virtual keys; Fusion's registry uses scan codes.
                        if (binding.vk && macro == binding.vk) {
                            eventModifiers.Replace(AsyncModifiers());
                            modifierSnapshot = eventModifiers.Current();
                            matched = modifierSnapshot == binding.modifiers;
                        } else if (device == RE::INPUT_DEVICE::kGamepad) {
                            matched = binding.primary && code == binding.primary &&
                                IsConfiguredControllerChordHeld();
                        }
                    }
                }
#ifdef K2040_QAM_MODERN_OWNER_QA
                if (targetKey || relevantModifier) {
                    log::Info("QAM shortcut probe: vk="+std::to_string(code)+
                        " down="+std::to_string(event->value!=0.0F)+
                        " target="+std::to_string(targetKey)+
                        " qjust="+std::to_string(justPressed)+
                        " disabled="+std::to_string(event->disabled)+
                        " handledStop="+std::to_string(handledStop)+
                        " eventModifiers="+std::to_string(modifierSnapshot)+
                        " asyncModifiers="+std::to_string(AsyncModifiers())+
                        " matched="+std::to_string(matched));
                }
#endif
                // QJustPressed already provides the edge. The lifecycle
                // reservation coalesces duplicate requests before open.
                // Do not consume a gameplay action before the deferred
                // open succeeds; Fusion owns modal input after focus.
                if (matched) GetFusionQamBridge().QueueOpen();
            }
        };
    }

    std::string GetControllerShortcutForFusion() { return GetControllerShortcut("quick"); }

    void SyncFusionBinding(std::string_view keyboard, std::string_view controller)
    {
        Binding next;
        const auto [vk, modifiers] = gameplay_keys::ToKeycode(keyboard);
        const int scan = vk && vk < 256 ? static_cast<int>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC)) : 0;
        next.key = vk >= 256 ? vk : scan > 0 ? static_cast<unsigned>(scan) : 0u;
        next.vk = vk;
        next.modifiers = modifiers;
        next.keyboard = keyboard;
        next.pad = controller;
        const auto split = controller.find('+');
        next.primary = PadCode(split == std::string_view::npos ? controller : controller.substr(split+1));
        if (split != std::string_view::npos && !PadCode(controller.substr(0,split))) next.primary = 0;
        std::lock_guard lock(inputMutex);
        if (binding.keyboard != next.keyboard || binding.pad != next.pad)
            log::Info("QAM input binding synchronized: " + next.keyboard + " / " + next.pad);
        binding = std::move(next);
    }

    std::pair<std::string,std::string> FusionBindingValues()
    {
        std::lock_guard lock(inputMutex);
        return {binding.keyboard, binding.pad};
    }

    namespace {
        constexpr ImGuiKey ImGuiKeyboardKey(unsigned vk) {
            if (vk >= 'A' && vk <= 'Z') return static_cast<ImGuiKey>(ImGuiKey_A + vk - 'A');
            if (vk >= '0' && vk <= '9') return static_cast<ImGuiKey>(ImGuiKey_0 + vk - '0');
            if (vk >= VK_F1 && vk <= VK_F12) return static_cast<ImGuiKey>(ImGuiKey_F1 + vk - VK_F1);
            switch (vk) {
            case VK_OEM_1: return ImGuiKey_Semicolon;
            case VK_OEM_PLUS: return ImGuiKey_Equal;
            case VK_OEM_COMMA: return ImGuiKey_Comma;
            case VK_OEM_MINUS: return ImGuiKey_Minus;
            case VK_OEM_PERIOD: return ImGuiKey_Period;
            case VK_OEM_2: return ImGuiKey_Slash;
            case VK_OEM_3: return ImGuiKey_GraveAccent;
            case VK_OEM_4: return ImGuiKey_LeftBracket;
            case VK_OEM_5: return ImGuiKey_Backslash;
            case VK_OEM_6: return ImGuiKey_RightBracket;
            case VK_OEM_7: return ImGuiKey_Apostrophe;
            default: break;
            }
            return ImGuiKey_None;
        }
        static_assert(ImGuiKeyboardKey(VK_OEM_1) == ImGuiKey_Semicolon &&
            ImGuiKeyboardKey(VK_OEM_PLUS) == ImGuiKey_Equal &&
            ImGuiKeyboardKey(VK_OEM_COMMA) == ImGuiKey_Comma &&
            ImGuiKeyboardKey(VK_OEM_MINUS) == ImGuiKey_Minus &&
            ImGuiKeyboardKey(VK_OEM_PERIOD) == ImGuiKey_Period &&
            ImGuiKeyboardKey(VK_OEM_2) == ImGuiKey_Slash &&
            ImGuiKeyboardKey(VK_OEM_3) == ImGuiKey_GraveAccent &&
            ImGuiKeyboardKey(VK_OEM_4) == ImGuiKey_LeftBracket &&
            ImGuiKeyboardKey(VK_OEM_5) == ImGuiKey_Backslash &&
            ImGuiKeyboardKey(VK_OEM_6) == ImGuiKey_RightBracket &&
            ImGuiKeyboardKey(VK_OEM_7) == ImGuiKey_Apostrophe);
    }

    int FusionImGuiKeyForVirtualKey(unsigned vk) {
        return static_cast<int>(ImGuiKeyboardKey(vk));
    }

    bool FusionOpenerDownInMenu()
    {
        std::lock_guard lock(inputMutex);
        if (binding.vk >= 258 && binding.vk <= 260)
            return ImGui::IsMouseDown(static_cast<int>(binding.vk - 256));
        const auto key = static_cast<ImGuiKey>(FusionImGuiKeyForVirtualKey(binding.vk));
        return key != ImGuiKey_None && ImGui::IsKeyDown(key);
    }

    bool FusionOpenerPressedInMenu()
    {
        std::lock_guard lock(inputMutex);
        const auto& io = ImGui::GetIO();
        const unsigned mods = (io.KeyShift?1u:0u) | (io.KeyCtrl?2u:0u) | (io.KeyAlt?4u:0u);
        if (mods != binding.modifiers) return false;
        if (binding.vk >= 258 && binding.vk <= 260)
            return ImGui::IsMouseClicked(static_cast<int>(binding.vk - 256), false);
        const auto key = static_cast<ImGuiKey>(FusionImGuiKeyForVirtualKey(binding.vk));
        return key != ImGuiKey_None && ImGui::IsKeyPressed(key, false);
    }

    void RegisterFusionInput()
    {
        static auto* opener = new Opener;
        static std::atomic_bool registered{false};
        // Fusion's RegisterFront returns without queuing if MenuControls is absent.
        if (!RE::MenuControls::GetSingleton() || registered.exchange(true)) return;
        fusionframework::input::RegisterFront(opener);
        fusionui::keys::Register("K2040_QAM", "Quick Attach Menu", [] {
            std::lock_guard lock(inputMutex);
            std::vector<fusionui::keys::Binding> result;
            fusionui::keys::Binding keyboard;
            keyboard.id = "openQuickMenu";
            keyboard.label = "Open Quick Attach";
            keyboard.source = "Quick Attach Menu";
            keyboard.key = static_cast<int>(binding.key);
            keyboard.modifiers = static_cast<int>(binding.modifiers);
            keyboard.exactModifiers = true;
            keyboard.contexts = {"Gameplay"};
            keyboard.trigger = "press";
            result.push_back(std::move(keyboard));
            if (binding.primary) {
                fusionui::keys::Binding pad;
                pad.id = "openQuickMenuPad";
                pad.label = "Open Quick Attach (controller)";
                pad.source = "Quick Attach Menu";
                pad.key = fusionui::keys::FromGamepadMask(binding.primary);
                pad.contexts = {"Gameplay"};
                pad.trigger = "press";
                pad.conditions = binding.pad;
                result.push_back(std::move(pad));
            }
            return result;
        });
        log::Info("Fusion native input and keybinding provider registered.");
    }
}
