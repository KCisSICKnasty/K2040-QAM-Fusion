#include <F4SE/F4SE.h>
#include <RE/Fallout.h>
#include "FusionTaskQueue.h"
#include <Windows.h>
#include <delayimp.h>
#include "FusionQamBridge.h"
#include "FusionInput.h"
#include "ControllerShortcuts.h"
#include "Logger.h"
#include "Settings.h"
#include "UserSettings.h"

namespace
{
    std::atomic_bool dataReady{false}, hostReady{false};
    // Resolve only the already F4SE-loaded, version-checked host. The game
    // plugin directory is not generally in the Windows DLL search path.
    FARPROC WINAPI ResolveFusion(unsigned notify, PDelayLoadInfo info) {
        if (notify != dliNotePreLoadLibrary || !info ||
            _stricmp(info->szDll, "FusionFramework.dll") != 0) return nullptr;
        return reinterpret_cast<FARPROC>(GetModuleHandleA("FusionFramework.dll"));
    }

    void PrepareLoadedGame(std::uint64_t ticket) {
        if (!hostReady.load() || !dataReady.load()) return;
        k2040::fusion_qam::QueueTask([ticket] {
            auto& menu = k2040::GetFusionQamBridge();
            if (!dataReady.load() || ticket != menu.GameTicket()) return;
            menu.AllowGame(ticket);
        });
    }

    void F4SEAPI MessageHandler(F4SE::MessagingInterface::Message* message)
    {
        if (!message) return;
        auto& menu = k2040::GetFusionQamBridge();
        switch (message->type) {
        case F4SE::MessagingInterface::kPostPostLoad:
            hostReady.store(menu.Initialize());
            if (hostReady.load()) k2040::RegisterFusionInput();
            break;
        case F4SE::MessagingInterface::kInputLoaded:
            if (hostReady.load()) k2040::RegisterFusionInput();
            break;
        case F4SE::MessagingInterface::kGameDataReady:
            // F4SE passes the boolean as the message data value, not a
            // pointer to a bool. The false phase must not activate QAM.
            dataReady.store(message->data != nullptr);
            if (!dataReady.load()) menu.InvalidateGame();
            else {
                if (!hostReady.load()) hostReady.store(menu.Initialize());
                if (hostReady.load()) k2040::RegisterFusionInput();
            }
            break;
        case F4SE::MessagingInterface::kPreLoadGame:
            menu.InvalidateGame();
            break;
        case F4SE::MessagingInterface::kPostLoadGame:
            if (message->data) PrepareLoadedGame(menu.GameTicket());
            else menu.InvalidateGame();
            break;
        case F4SE::MessagingInterface::kNewGame:
            // Creation precedes actual gameplay. The opener and settings
            // must still pass their real loaded-player/menu checks.
            PrepareLoadedGame(menu.InvalidateGame());
            break;
        default: break;
        }
    }
}

extern "C" const PfnDliHook __pfnDliNotifyHook2 = ResolveFusion;

F4SE_EXPORT bool F4SEAPI F4SEPlugin_Query(const F4SE::QueryInterface* f4se, F4SE::PluginInfo* info)
{
    if (!f4se || !info || f4se->IsEditor() || f4se->RuntimeVersion() != REL::Version{1, 10, 163, 0})
        return false;
    info->infoVersion = F4SE::PluginInfo::kVersion;
    info->name = "K2040_Quick_Attach_Menu";
    info->version = 0x000500E4;
    return true;
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* f4se)
{
    if (!f4se || f4se->RuntimeVersion() != REL::Version{1, 10, 163, 0}) return false;
    F4SE::Init(f4se);
    k2040::ReloadSettings();
    k2040::LoadUserPreferences();
    k2040::log::Init(k2040::GetQuickMenuPreferences().loggingEnabled);
    k2040::InitializeControllerShortcuts();
    const auto* messaging = F4SE::GetMessagingInterface();
    return messaging && messaging->RegisterListener(MessageHandler);
}
