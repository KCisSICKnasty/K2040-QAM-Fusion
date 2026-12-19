#include "ControllerShortcuts.h"

#include "Logger.h"
#include "HubChordPolicy.h"

#include <Windows.h>
#include <Xinput.h>

#include <array>
#include <chrono>
#include <charconv>
#include <sstream>
#include <atomic>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace
{
    constexpr std::uint32_t kLeftTrigger = 0x10000u;
    constexpr std::uint32_t kRightTrigger = 0x20000u;
    constexpr auto kSettingsFile = "Data/F4SE/Plugins/K2040_Quick_Attach_Menu/ControllerShortcuts.ini";
    const std::filesystem::path kHubUserFile =
        std::filesystem::path("Data") / "MCM" / "Settings" / "K2040_Quick_Attach_Menu.ini";
    // Pre-correction experimental Hub bindings are read-only fallbacks.
    // Never rewrite them: they may also contain another mod's preferences.
    const std::filesystem::path kOldHubUserFile =
        std::filesystem::path("Data") / "MCM" / "Settings" / "K2040_Mods.ini";
    constexpr std::size_t kHubIniMaxBytes = 128u * 1024u;
    constexpr std::array<std::string_view, 17> kHubButtonNames{
        "None", "A", "B", "X", "Y", "DUp", "DDown", "DLeft", "DRight",
        "LB", "RB", "LT", "RT", "Start", "Back", "LS", "RS"
    };
    struct Button
    {
        std::string_view name;
        std::uint32_t mask;
    };

    constexpr std::array<Button, 16> kButtons{{
        { "A", XINPUT_GAMEPAD_A }, { "B", XINPUT_GAMEPAD_B },
        { "X", XINPUT_GAMEPAD_X }, { "Y", XINPUT_GAMEPAD_Y },
        { "LB", XINPUT_GAMEPAD_LEFT_SHOULDER }, { "RB", XINPUT_GAMEPAD_RIGHT_SHOULDER },
        { "LT", kLeftTrigger }, { "RT", kRightTrigger },
        { "Back", XINPUT_GAMEPAD_BACK }, { "Start", XINPUT_GAMEPAD_START },
        { "LS", XINPUT_GAMEPAD_LEFT_THUMB }, { "RS", XINPUT_GAMEPAD_RIGHT_THUMB },
        { "DUp", XINPUT_GAMEPAD_DPAD_UP }, { "DDown", XINPUT_GAMEPAD_DPAD_DOWN },
        { "DLeft", XINPUT_GAMEPAD_DPAD_LEFT }, { "DRight", XINPUT_GAMEPAD_DPAD_RIGHT }
    }};

    std::string g_quickBinding = "None";
    std::atomic<std::uint64_t> g_quickChord{0};
    std::atomic_bool g_requireControllerRelease{true};

    std::string TrimLine(std::string value)
    {
        const auto front = value.find_first_not_of(" \t\r\n");
        if (front == std::string::npos) return {};
        const auto last = value.find_last_not_of(" \t\r\n");
        return value.substr(front, last - front + 1);
    }

    std::optional<unsigned> ParseHubButton(std::string_view name)
    {
        for (unsigned i = 0; i < kHubButtonNames.size(); ++i)
            if (kHubButtonNames[i] == name) return i;
        return std::nullopt;
    }

    std::uint32_t HubMask(unsigned index)
    {
        if (index >= kHubButtonNames.size() || !index) return 0;
        for (const auto& button : kButtons)
            if (button.name == kHubButtonNames[index]) return button.mask;
        return 0;
    }

    struct IniBinding
    {
        bool present = false;
        unsigned primary = 0;
        unsigned held = 0;
    };

    IniBinding ReadIniBinding(const std::filesystem::path& file,
        std::string_view primaryField, std::string_view heldField)
    {
        IniBinding result;
        std::error_code error;
        if (!std::filesystem::is_regular_file(file, error) || error)
            return result;
        const auto size = std::filesystem::file_size(file, error);
        if (error || size > kHubIniMaxBytes) return result;
        std::ifstream source(file);
        if (!source) return result;

        bool inController = false;
        bool sawPrimary = false, sawHeld = false;
        std::string line;
        const auto number = [](std::string_view value) -> unsigned {
            unsigned parsed = 0;
            const auto out = std::from_chars(value.data(), value.data()+value.size(), parsed);
            return out.ec == std::errc{} && out.ptr == value.data()+value.size() &&
                parsed <= 16 ? parsed : 0;
        };
        while (std::getline(source, line)) {
            const std::string clean = TrimLine(line);
            if (clean.starts_with("[") && clean.ends_with("]")) {
                inController = clean == "[Controller]";
                continue;
            }
            if (!inController || clean.starts_with("#") || clean.starts_with(";"))
                continue;
            const auto equals = clean.find('=');
            if (equals == std::string::npos) continue;
            const auto field = TrimLine(clean.substr(0,equals));
            const auto value = TrimLine(clean.substr(equals+1));
            if (field == primaryField) {
                result.primary = number(value);
                sawPrimary = true;
            } else if (field == heldField) {
                result.held = number(value);
                sawHeld = true;
            }
        }
        if (!source.eof() && source.fail()) return {};
        result.present = sawPrimary && sawHeld;
        if (result.primary && result.primary == result.held)
            result.primary = result.held = 0;
        if (!result.primary) result.held = 0;
        return result;
    }

    IniBinding ReadIndependentBinding()
    {
        IniBinding result;
        const std::filesystem::path file(kSettingsFile);
        std::error_code error;
        if(!std::filesystem::is_regular_file(file,error) || error ||
           std::filesystem::file_size(file,error)>kHubIniMaxBytes || error)
            return result;
        std::ifstream input(file);
        if(!input)return result;
        std::string line;
        while(std::getline(input,line)){
            if(!line.starts_with("Quick="))continue;
            auto value=std::string_view(line).substr(6);
            if(!value.empty() && value.back()=='\r')value.remove_suffix(1);
            const auto at=value.find('+');
            const auto first=at==std::string_view::npos?value:value.substr(at+1);
            const auto second=at==std::string_view::npos?
                std::string_view{"None"}:value.substr(0,at);
            const auto primary=ParseHubButton(first),held=ParseHubButton(second);
            if(!primary || !held || (!*primary && *held) ||
               (*primary && *primary==*held))return {};
            result={true,*primary,*held};
            return result;
        }
        return {};
    }

    bool PersistBindings(std::string_view quick);

    // The owner file is authoritative. Legacy MCM data is an optional,
    // one-time migration input only, never a runtime dependency.
    void PublishController(unsigned primary, unsigned held)
    {
        g_quickBinding=primary?
            (held?std::string(kHubButtonNames[held])+"+":"")+
                std::string(kHubButtonNames[primary]):"None";
        g_requireControllerRelease=true;
        const auto packed=std::uint64_t(HubMask(primary)) |
            (std::uint64_t(HubMask(held))<<32);
        g_quickChord.store(packed,std::memory_order_release);
    }

    bool WriteController(unsigned primary, unsigned held)
    {
        if(primary>16 || held>16 || (!primary && held) ||
           (primary && primary==held))return false;
        const std::string chord=primary?
            (held?std::string(kHubButtonNames[held])+"+":"")+
                std::string(kHubButtonNames[primary]):"None";
        if(!PersistBindings(chord))return false;
        PublishController(primary,held);
        return true;
    }

    std::optional<std::uint32_t> ParseBinding(std::string_view value)
    {
        if (value == "None") return 0;
        if (value.empty() || value.size() > 24) return std::nullopt;
        const auto separator = value.find('+');
        if (separator != std::string_view::npos &&
            (separator == 0 || separator == value.size() - 1 ||
             value.find('+', separator + 1) != std::string_view::npos)) {
            return std::nullopt;
        }

        const auto first = separator == std::string_view::npos ? value : value.substr(0, separator);
        const auto second = separator == std::string_view::npos ? std::string_view{} : value.substr(separator + 1);
        const auto toMask = [](std::string_view text) {
            for (const auto& button : kButtons) {
                if (button.name == text) return button.mask;
            }
            return std::uint32_t{ 0 };
        };
        const auto a = toMask(first);
        if (!a) return std::nullopt;
        if (separator == std::string_view::npos) return a;
        const auto b = toMask(second);
        if (!b || b == a) return std::nullopt;
        return a | b;
    }

    bool PersistBindings(std::string_view quick)
    {
        const std::filesystem::path target(kSettingsFile);
        const auto temporary = std::filesystem::path(target.string() + ".tmp");
        std::error_code error;
        std::filesystem::create_directories(target.parent_path(), error);
        if (error) return false;

        {
            std::ofstream output(temporary, std::ios::trunc | std::ios::binary);
            if (!output) return false;
            output << "[ControllerShortcuts]\nQuick=" << quick << "\n";
            output.flush();
            if (!output.good()) return false;
        }

        if (!MoveFileExA(temporary.string().c_str(), target.string().c_str(),
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            std::filesystem::remove(temporary, error);
            return false;
        }
        return true;
    }

    using XInputStateFn = DWORD (WINAPI*)(DWORD, XINPUT_STATE*);

    XInputStateFn ResolveXInputState()
    {
        static XInputStateFn getState = [] {
            for (const wchar_t* library : { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" }) {
                auto* module = LoadLibraryW(library);
                if (!module) continue;
                if (auto* proc = GetProcAddress(module, "XInputGetState")) {
                    return reinterpret_cast<XInputStateFn>(proc);
                }
                FreeLibrary(module);
            }
            return static_cast<XInputStateFn>(nullptr);
        }();
        return getState;
    }

    std::uint32_t ReadControllerButtons()
    {
        auto getState = ResolveXInputState();
        if (!getState) return 0;

        // Read one physical/Steam Input virtual controller, never combine
        // buttons from different players into a synthetic shortcut.
        for (DWORD player = 0; player < XUSER_MAX_COUNT; ++player) {
            XINPUT_STATE state{};
            if (getState(player, &state) != ERROR_SUCCESS) continue;
            std::uint32_t down = state.Gamepad.wButtons;
            if (state.Gamepad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) down |= kLeftTrigger;
            if (state.Gamepad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) down |= kRightTrigger;
            if (down) return down;
        }
        return 0;
    }
}

namespace k2040
{
    void InitializeControllerShortcuts()
    {
        auto own=ReadIndependentBinding();
        // Missing and explicitly unbound are distinct. Never replace an
        // existing malformed file or an intentional "None" with old data.
        std::error_code ec;
        const auto fileExists=std::filesystem::exists(kSettingsFile,ec);
        if(!own.present && !fileExists && !ec){
            auto old=ReadIniBinding(kHubUserFile,
                "iQuickAttachPadPrimary","iQuickAttachPadModifier");
            if(!old.present)old=ReadIniBinding(kOldHubUserFile,
                "iQuickAttachPadPrimary","iQuickAttachPadModifier");
            if(old.present && WriteController(old.primary,old.held))return;
        }
        PublishController(own.primary,own.held);
    }

    std::string GetControllerShortcut(std::string_view action)
    {
        return action=="quick"?g_quickBinding:"None";
    }

    bool SetControllerShortcut(std::string_view action, std::string_view binding)
    {
        if(action!="quick" || !ParseBinding(binding))return false;
        const auto sep=binding.find('+');
        const auto main=sep==std::string_view::npos?binding:binding.substr(sep+1);
        const auto heldName=sep==std::string_view::npos?
            std::string_view("None"):binding.substr(0,sep);
        const auto primary=ParseHubButton(main);
        const auto held=ParseHubButton(heldName);
        return primary && held && WriteController(*primary,*held);
    }

    bool ResetControllerShortcuts()
    {
        // Persist an explicit unbound setting so old MCM data cannot revive.
        return WriteController(0,0);
    }

    int ReadControllerStickSector()
    {
        const auto getState = ResolveXInputState();
        if (!getState) return -1;
        for (DWORD player = 0; player < XUSER_MAX_COUNT; ++player) {
            XINPUT_STATE state{};
            if (getState(player, &state) != ERROR_SUCCESS) continue;
            const auto& pad = state.Gamepad;
            // Prefer the left stick, with right stick as a fallback.
            // A generous dead zone prevents accidental selection drift.
            const auto quantize = [](SHORT x, SHORT y) -> int {
                const auto xx = static_cast<double>(x);
                const auto yy = static_cast<double>(y);
                if (xx * xx + yy * yy < 12500.0 * 12500.0) return -1;
                constexpr double kPi = 3.14159265358979323846;
                double angle = std::atan2(xx, yy);
                if (angle < 0) angle += 2.0 * kPi;
                return static_cast<int>(angle * 72.0 / (2.0 * kPi)) % 72;
            };
            const int left = quantize(pad.sThumbLX, pad.sThumbLY);
            if (left >= 0) return left;
            return quantize(pad.sThumbRX, pad.sThumbRY);
        }
        return -1;
    }

    bool IsConfiguredControllerChordHeld()
    {
        const auto chord = g_quickChord.load(std::memory_order_acquire);
        const auto primary = static_cast<std::uint32_t>(chord);
        const auto held = static_cast<std::uint32_t>(chord >> 32);
        const auto down = ReadControllerButtons();
        return primary && (down & primary) == primary && (down & held) == held;
    }

    void PollControllerShortcutEdges(bool suppressed, bool& quick)
    {
        quick = false;
        const auto down = ReadControllerButtons();
        static std::uint32_t previous = 0;
        const auto before = previous;
        previous = down;

        // A newly assigned shortcut never fires from buttons held during its
        // assignment. Both buttons must be released before activation.
        if (g_requireControllerRelease.load()) {
            if (down == 0) g_requireControllerRelease = false;
            return;
        }
        if (suppressed || down == 0) return;

        const auto chord=g_quickChord.load(std::memory_order_acquire);
        // No Minimap settings or other optional owner is consulted. Current
        // Minimap has no independent controller gameplay shortcut.
        quick=hub_chord::Rising(static_cast<std::uint32_t>(chord),
            static_cast<std::uint32_t>(chord>>32),before,down);
    }
}
