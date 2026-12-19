#include "FusionQamBridge.h"
#include "FusionHostImports.h"
#include "QuickMenuRenderer.h"
#include "QuickMenuSurface.h"
#include "AppearanceProfiles.h"
#include "GameplayMenuPolicy.h"
#include "AttachmentTransaction.h"
#include "EquippedWeaponRefresh.h"
#include "FusionInput.h"
#include "GameplayKeybindPolicy.h"
#include "ControllerShortcuts.h"
#include "Logger.h"
#include "UserSettings.h"

#include <F4SE/F4SE.h>
#include <RE/Fallout.h>
#include <fusionui/Common.h>
#include <fusionframework/Version.h>
#include <fusionui/Settings.h>
#include "FusionTaskQueue.h"
#include <fusionui/modern/Theme.h>
#include <fusionui/modern/SkinWidgets.h>
#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <array>
#include <utility>
#include <Windows.h>

namespace k2040
{
    namespace {
        namespace theme=fusionui::modern::theme;
        void ApplyQamAppearance(const QuickMenuPreferences& prefs) {
        fusion_qam::shortenNames=prefs.shortenClockLabels;
        fusion_qam::densityFactor=fusion_qam::DensityFactor(prefs.menuDensity);
        const auto hex=[](const std::string& value) {
            const auto rgb=std::stoul(value.substr(1),nullptr,16);
            return IM_COL32((rgb>>16)&255,(rgb>>8)&255,rgb&255,255);
        };
        auto panel=theme::Backdrop(theme::Surface);
        fusion_qam::MenuPalette colors{panel,theme::Border,theme::Text,theme::Muted,
            theme::Accent,theme::SelectionFill(),theme::SelectionText(),theme::Ok,0};
        if(prefs.fusionCustomAppearance) {
            colors.panel=hex(prefs.customPanel);
            colors.text=hex(prefs.customText);
            colors.accent=hex(prefs.customAccent);
            colors.edge=fusion_qam::InkBlend(colors.panel,colors.text,.45F);
            colors.muted=fusion_qam::InkBlend(colors.text,colors.panel,.50F);
            colors.selection=fusion_qam::InkBlend(colors.panel,colors.accent,.32F);
            colors.selectionText=colors.text;
            if(!prefs.fusionAutomaticInstalled) colors.installed=hex(prefs.customInstalled);
        }
        if(!prefs.fusionCustomAppearance||prefs.fusionAutomaticInstalled)
            colors.installed=fusion_qam::InstalledContrast(colors);
        colors.installedFill=fusion_qam::InkBlend(colors.panel,colors.installed,.13F);
        // The host exposes background opacity, not a separate foreground
        // setting. Inherit its actual text/border alpha unless overridden.
        const float background=prefs.fusionOwnBackgroundOpacity?
            static_cast<float>(prefs.fusionBackgroundOpacity):theme::CurrentAppearance().backgroundOpacity;
        fusion_qam::SetMenuPalette(fusion_qam::ResolveOpacity(colors,background,
            prefs.fusionOwnForegroundOpacity?std::optional{static_cast<float>(prefs.fusionForegroundOpacity)}:std::nullopt));
        }
        ImFont* QamFont(const QuickMenuPreferences& prefs) {
            auto* font=theme::CurrentFonts().body;
            if(prefs.fusionCustomAppearance && prefs.fusionFont!="automatic")
                for(auto* candidate:ImGui::GetIO().Fonts->Fonts)
                    if(candidate && prefs.fusionFont==candidate->GetDebugName()) {font=candidate;break;}
            return font;
        }
        float QamFontScale(const QuickMenuPreferences& prefs) {
            return prefs.fusionCustomAppearance?static_cast<float>(prefs.fusionFontScale):1.0F;
        }
        void ObserveEquipment(const char* stage, std::uint32_t weaponId = 0)
        {
            const auto* ui = RE::UI::GetSingleton();
            const auto* main = RE::Main::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* inventory = player ? player->inventoryList : nullptr;
            std::string info = std::string("QAM interface diagnostic ") + stage +
                ": freezeTime=" + (main && main->freezeTime ? "true" : "false") +
                ", fusionPauseMenu=" + (ui && ui->GetMenuOpen(RE::BSFixedString("FUSIONUI_PauseCursorMenu")) ? "true" : "false") +
                ", fusionCursorMenu=" + (ui && ui->GetMenuOpen(RE::BSFixedString("FUSIONUI_CursorMenu")) ? "true" : "false");
            if (inventory) {
                RE::BSAutoReadLock lock{inventory->rwLock};
                for (auto& item : inventory->data) {
                    if (!item.object || (weaponId && item.object->GetFormID() != weaponId)) continue;
                    for (auto* stack = item.stackData.get(); stack; stack = stack->nextStack.get()) {
                        if (!stack->IsEquipped()) continue;
                        info += ", worn=" + std::to_string(item.object->GetFormID()) +
                            "/flags=" + std::to_string(stack->flags.underlying()) +
                            "/count=" + std::to_string(stack->GetCount()) +
                            "/equipLocked=" + (stack->flags.any(RE::BGSInventoryItem::Stack::Flag::kEquipStateLocked) ? "true" : "false");
                    }
                }
            }
            log::Info(info);
        }
    }

    FusionQamBridge& GetFusionQamBridge()
    {
        // Fusion retains client addresses for the process lifetime.
        static auto* bridge = new FusionQamBridge;
        return *bridge;
    }

    bool FusionQamBridge::Initialize()
    {
        if (registered_.load()) return true;
        const auto host = GetModuleHandleW(L"FusionFramework.dll");
        // Validate the legacy version getter itself before invoking it.
        // Forwarded exports and pointers into another allocation are not
        // part of the verified callable host interface.
        const auto callable = [host](const char* name) -> FARPROC {
            const auto address=host?GetProcAddress(host,name):nullptr;
            MEMORY_BASIC_INFORMATION region{};
            if(!address || !VirtualQuery(reinterpret_cast<const void*>(address),&region,sizeof(region)))
                return nullptr;
            if(region.AllocationBase!=host || region.State!=MEM_COMMIT ||
                region.Type!=MEM_IMAGE || (region.Protect&PAGE_GUARD)) return nullptr;
            switch(region.Protect&0xff) {
            case PAGE_EXECUTE:
            case PAGE_EXECUTE_READ:
            case 0x40: // PAGE_EXECUTE_READWRITE (SDK prelude undefines the macro)
            case PAGE_EXECUTE_WRITECOPY: return address;
            default: return nullptr;
            }
        };
        const auto version=reinterpret_cast<std::uint32_t(*)()>(callable("FusionFramework_Version"));
        constexpr std::uint32_t required = (FUSIONFRAMEWORK_VERSION_MAJOR << 20) |
            (FUSIONFRAMEWORK_VERSION_MINOR << 10) | FUSIONFRAMEWORK_VERSION_PATCH;
        static_assert(required == ((1u << 20) | (4u << 10)), "Review Fusion ABI before changing the SDK target");
        if (!version || !fusion_qam::CompatibleHost(version(), required)) {
            log::Warn("Fusion QAM requires a callable compatible Fusion Framework 1.4+ legacy ABI.");
            return false;
        }
        // Refuse every absent callable import before registering the first client.
        if(const auto* missing=fusion_qam::FirstMissingHostExport([&](const char* name) {
            return callable(name)!=nullptr;
        })) {
            log::Warn(std::string("Fusion QAM required host export missing or invalid: ")+missing);
            return false;
        }
        fusionui::ClientOptions menu;
        menu.name = "K2040_QAM";
        menu.modal = true;
        menu.opensAtTitle = false;
        menu.showsOverPauseMenu = false;
        menu.pausesGame = false; // original QAM runs in a live, nonpausing gameplay context
        if (!registeredMenu_) registeredMenu_ = fusionui::Register(*this, menu);
        fusionui::ClientOptions settings;
        settings.name = "K2040_QAM_Settings";
        settings.settings = true;
        settings.capturesCharacters = true; // shared settings search
        settings.settingsCategory = "Quick Attach Menu";
        settings.settingsLabel = "Settings";
        settings.settingsVersion = "0.5.228-fusion-experimental";
        if (!registeredSettings_) registeredSettings_ = fusionui::Register(settings_, settings);
        if (registeredSettings_) {
            const std::array entries{
                fusionui::SettingsEntry{"Menu layout", "Appearance",
                    "Choose Cascade, Horizontal Bar, Radial, Compact Hybrid, Orbit or Clock.", ""},
                fusionui::SettingsEntry{"Simplify attachment names", "Appearance","Remove redundant category names; full names remain in tooltips.",""},
                fusionui::SettingsEntry{"Menu density", "Appearance","Compact, Comfortable or Spacious padding.",""},
                fusionui::SettingsEntry{"Menu scale", "Appearance","Scale and position for the selected layout.",""},
                fusionui::SettingsEntry{"Opacity", "Appearance","Independent background opacity and foreground opacity; follow Fusion or override.",""},
                fusionui::SettingsEntry{"Advanced appearance", "Appearance","Follow Fusion or customize QAM colors, font and saved themes.",""},
                fusionui::SettingsEntry{"Close after applying an attachment", "Behavior",
                    "Close Quick Attach after a successful attachment change.", ""},
                fusionui::SettingsEntry{"Cheat mode (experimental)", "Behavior",
                    "Use attachments without consuming loose mods; compatibility checks remain active.", ""},
                fusionui::SettingsEntry{"Keyboard shortcut", "Controls", "Change the gameplay opening chord.", ""},
                fusionui::SettingsEntry{"Controller shortcut", "Controls", "Change the gameplay controller chord.", ""}};
            fusionui::SetSettingsIndex(settings_, entries);
        }
        settings.name = "K2040_QAM_Builder_Settings";
        settings.settingsLabel = "Menu Builder";
        if (!registeredBuilder_) registeredBuilder_ = fusionui::Register(builderSettings_, settings);
        if (registeredBuilder_) {
            const std::array entries{
                fusionui::SettingsEntry{"Menu Builder", "Equipped weapon",
                    fusion_qam::BuilderHelp, ""}};
            fusionui::SetSettingsIndex(builderSettings_, entries);
        }
        const bool ok = registeredMenu_ && registeredSettings_ && registeredBuilder_;
        registered_.store(ok);
        if (ok) {
            SyncFusionBinding(GetQuickMenuPreferences().quickMenuHotkey, GetControllerShortcutForFusion());
            log::Info("Fusion QAM native clients registered; renderer availability checked at use.");
        }
        return ok;
    }

    namespace {
        class BlockingMenuWatch final : public RE::BSTEventSink<RE::MenuOpenCloseEvent> {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& e,
                RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override {
                if (e.opening && (e.menuName == RE::PauseMenu::MENU_NAME ||
                    e.menuName == RE::LoadingMenu::MENU_NAME || e.menuName == RE::MainMenu::MENU_NAME))
                    GetFusionQamBridge().CloseForHostTransition();
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // Called only on the serialized F4SE task before QAM opens.
        void RegisterBlockingMenuWatch() {
            static auto* sink = new BlockingMenuWatch;
            static RE::UI* registered = nullptr;
            auto* ui = RE::UI::GetSingleton();
            if (ui && ui != registered) {
                ui->RegisterSink<RE::MenuOpenCloseEvent>(sink);
                registered = ui;
            }
        }
    }

    bool FusionQamBridge::MutationAvailable() const
    {
        const auto* ui = RE::UI::GetSingleton();
        return fusion_qam::InGameTask() && ui && LoadedGameAvailable() &&
            !ui->GetMenuOpen(RE::BSFixedString(RE::PauseMenu::MENU_NAME.data()));
    }

    bool FusionQamBridge::LoadedGameAvailable() const
    {
        const auto* ui = RE::UI::GetSingleton();
        const auto* player = RE::PlayerCharacter::GetSingleton();
        return ui && player && player->parentCell &&
            !ui->GetMenuOpen(RE::BSFixedString(RE::MainMenu::MENU_NAME.data())) &&
            !ui->GetMenuOpen(RE::BSFixedString(RE::LoadingMenu::MENU_NAME.data())) &&
            !ui->GetMenuOpen(RE::BSFixedString("FaderMenu"));
    }

    std::string FusionQamBridge::GameplayBlockedReason() const
    {
        const auto* main = RE::Main::GetSingleton();
        if (!main || !fusion_qam::InGameTask()) return "outside serialized F4SE task";
        if (!LoadedGameAvailable()) return "game not ready or loading/fading";
        if (!main->gameActive || main->freezeTime) return "game inactive or frozen";
        return InputMenuBlockedReason();
    }

    std::string FusionQamBridge::InputMenuBlockedReason() const
    {
        const auto* ui = RE::UI::GetSingleton();
        if (!ui) return "UI not ready";
        const auto* controls = RE::ControlMap::GetSingleton();
        if (!controls || controls->byTextEntryCount > 0) return "text input active or controls unavailable";
        // Fusion HUD and Map both exclude the persistent button hint bar.
        // Check the actual menu names and input flags, not HUD visibility.
        const RE::BSAutoReadLock lock{RE::UI::GetMenuMapRWLock()};
        for (const auto& [name, entry] : ui->menuMap) {
            const auto* menu = entry.menu.get();
            if (!menu || !menu->OnStack()) continue;
            const std::string_view label{name.c_str()};
            const bool claimsInput = menu->menuFlags.any(RE::UI_MENU_FLAGS::kPausesGame,
                RE::UI_MENU_FLAGS::kModal, RE::UI_MENU_FLAGS::kInventoryItemMenu,
                RE::UI_MENU_FLAGS::kUsesMenuContext, RE::UI_MENU_FLAGS::kUsesCursor);
            if (fusion_qam::BlocksGameplay(label, claimsInput))
                return "blocking menu: " + std::string(label);
        }
        return {};
    }

    bool FusionQamBridge::GameplayAvailable() const
    {
        return GameplayBlockedReason().empty();
    }

    void FusionQamBridge::SyncSettings()
    {
        const auto prefs = GetQuickMenuPreferences();
        { std::lock_guard lock(mutex_); appearancePrefs_=prefs; }
        presentation_.store(fusion_qam::ParsePresentation(prefs.presentation));
        closeAfterApply_.store(prefs.closeAfterApply);
        cheatMode_.store(prefs.cheatMode);
        settingsWritable_.store(GetUserSettingsDiagnostics().saveAllowed);
        SyncFusionBinding(prefs.quickMenuHotkey, GetControllerShortcutForFusion());
    }

    std::uint64_t FusionQamBridge::InvalidateGame()
    {
        std::uint64_t ticket, session;
        {
            std::lock_guard lock(mutex_);
            state_.invalidateGame();
            snapshot_.reset();
            ticket = state_.game;
            session = state_.session;
        }
        settingsWritable_.store(false);
        if (registered_.load()) QueueClose(session);
        return ticket;
    }

    void FusionQamBridge::AllowGame(std::uint64_t ticket)
    {
        {
            std::lock_guard lock(mutex_);
            if (!state_.allowGame(ticket)) return;
        }
        // Game-data validation is deferred until a serialized F4SE task
        // and loaded-player state; tasks may also drain during loading.
        (void)ValidateReadyGame(ticket);
    }

    bool FusionQamBridge::GameCurrent(std::uint64_t ticket) const
    {
        std::lock_guard lock(mutex_);
        return state_.eligible && state_.game == ticket;
    }

    bool FusionQamBridge::ValidateReadyGame(std::uint64_t ticket)
    {
        const auto* main = RE::Main::GetSingleton();
        if (!main || !fusion_qam::InGameTask() || !GameCurrent(ticket) || !LoadedGameAvailable())
            return false;
        RegisterBlockingMenuWatch();
        if (validatedGame_ != ticket) {
            ValidateUserPreferencesAgainstLoadedForms();
            validatedGame_ = ticket;
            SyncSettings();
        }
        return true;
    }

    std::uint64_t FusionQamBridge::GameTicket() const
    {
        std::lock_guard lock(mutex_);
        return state_.game;
    }

    bool FusionQamBridge::QueueOpen()
    {
        if (!registered_.load()) return false;
        // Read-only request-time menu check, matching the native Fusion
        // Map/HUD pattern. The serialized task repeats all checks before
        // accessing weapon data, including the save/session ticket.
        if (const auto reason = InputMenuBlockedReason(); !reason.empty()) {
            log::Info("QAM input rejected: " + reason);
            return false;
        }
        std::uint64_t ticket, revision;
        {
            std::lock_guard lock(mutex_);
            if (!state_.reserveOpen()) {
                log::Info(state_.unsafe ? "QAM opener rejected: restoration not verified; reload test save." :
                    "QAM opener rejected: game/session/settings gate.");
                return false;
            }
            ticket = state_.game;
            revision = state_.revision;
        }
        log::Info("QAM opener queued to serialized F4SE task.");
        return fusion_qam::TryQueueOnce(fusion_qam::QueueTask,[this,ticket,revision] {
            OpenOnGameThread(ticket,revision);
            std::lock_guard lock(mutex_);
            state_.cancelOpen(ticket,revision);
        },[this,ticket,revision](bool started) {
            std::uint64_t session;
            bool close=false;
            {
                std::lock_guard lock(mutex_);
                session=state_.session;
                if(started) close=state_.failOpen(ticket,revision);
                else state_.cancelOpen(ticket,revision);
            }
            if(close) ScheduleClose(session);
            log::Warn("Fusion QAM open request failed.");
        },[this,ticket,revision] {
            std::lock_guard lock(mutex_);
            state_.cancelOpen(ticket,revision);
        });
    }

    void FusionQamBridge::OpenOnGameThread(std::uint64_t ticket, std::uint64_t revision)
    {
        {
            std::lock_guard lock(mutex_);
            if (!state_.openerCurrent(ticket, revision)) {
                log::Info("QAM opener cancelled: stale session.");
                return;
            }
        }
        if (!fusion_qam::InGameTask()) return;
        log::Info("QAM opener entered serialized F4SE task.");
        if (!fusionui::Available()) { log::Info("QAM opener rejected: Fusion renderer unavailable."); return; }
        if (const auto reason = GameplayBlockedReason(); !reason.empty()) {
            log::Info("QAM opener rejected: " + reason);
            return;
        }
        if (!ValidateReadyGame(ticket)) { log::Info("QAM opener rejected: game validation not ready."); return; }
        auto weapon = GetEquippedWeaponInfo();
        const auto prefs = GetQuickMenuPreferences();
        auto menu = BuildEcoWeaponMenu_ReadOnly(weapon, prefs.cheatMode, prefs.cheatMode);
        if (!menu.valid || menu.userHidden) {
            log::Info("QAM opener rejected: weapon menu invalid or hidden.");
            return;
        }
        if (RegisterOrUpdateWeapon(menu) && GetUserSettingsDiagnostics().saveAllowed) SaveUserPreferences();
        ApplyVisibilityPreferences(menu);
        if (menu.userHidden || !GameplayAvailable()) {
            log::Info("QAM opener rejected: weapon hidden or gameplay changed.");
            return;
        }
        {
            std::lock_guard lock(mutex_);
            if (!state_.begin(ticket, revision)) return;
            snapshot_ = std::make_shared<Snapshot>(Snapshot{state_.game, state_.session, state_.revision,
                std::move(weapon), std::move(menu), {}, prefs.cheatMode, false});
        }
        if (!fusionui::Open(*this)) {
            OnFocusChanged(false);
            log::Info("Fusion QAM open declined by the host.");
        } else {
            // Fusion may defer the actual open if this callback runs on
            // an engine job. Do not equate submission with a visible modal.
            const auto snap = ReadSnapshot();
            if (snap) fusion_qam::TryQueueOnce(fusion_qam::QueueTask,[this, session = snap->session] {
                bool opening;
                {
                    std::lock_guard lock(mutex_);
                    opening = state_.session == session &&
                        state_.phase == fusion_qam::Lifecycle::Phase::Opening;
                }
                if (opening) {
                    log::Warn("Fusion QAM host open did not settle.");
                    QueueClose(session);
                }
            },[this,session=snap->session](bool) {QueueClose(session);},
                [this,session=snap->session] {
                    std::lock_guard lock(mutex_);
                    state_.abandonOpeningBarrier(session);
                });
        }
    }

    std::shared_ptr<const FusionQamBridge::Snapshot> FusionQamBridge::ReadSnapshot() const
    {
        std::lock_guard lock(mutex_);
        return snapshot_;
    }

    bool FusionQamBridge::Current(const Snapshot& snapshot) const
    {
        std::lock_guard lock(mutex_);
        return state_.current(snapshot.game, snapshot.session, snapshot.revision) &&
            snapshot_.get() == &snapshot;
    }

    void FusionQamBridge::OnFocusChanged(bool focused)
    {
        if (focused) {
            std::lock_guard lock(mutex_);
            state_.focus(true);
            if (state_.phase == fusion_qam::Lifecycle::Phase::Open)
                log::Info("Fusion QAM focused and open.");
            return;
        }
        // OpenOver may cover us without closing the host client. Treat
        // loss of focus as a close request, not a completed close.
        CloseForHostTransition();
    }

    void FusionQamBridge::CloseForHostTransition()
    {
        if (!registered_.load()) return;
        std::uint64_t session;
        {
            std::lock_guard lock(mutex_);
            session = state_.session;
            if (!state_.interrupt()) return;
        }
        ScheduleClose(session);
    }

    void FusionQamBridge::QueueClose(std::uint64_t session)
    {
        {
            std::lock_guard lock(mutex_);
            if (!state_.close(session)) return;
        }
        ScheduleClose(session);
    }

    void FusionQamBridge::CloseFailed(std::uint64_t session,bool report)
    {
        {
            std::lock_guard lock(mutex_);
            if(!state_.failClose(session)) return;
        }
        if(report) log::Warn("Fusion QAM close did not settle; mutation disabled.");
    }

    void FusionQamBridge::ScheduleClose(std::uint64_t session)
    {
        const auto failed=[this,session](bool){CloseFailed(session);};
        const auto abandoned=[this,session]{CloseFailed(session,false);};
        fusion_qam::TryQueueOnce(fusion_qam::QueueTask,[this,session,failed,abandoned] {
            {
                std::lock_guard lock(mutex_);
                if(state_.session!=session||state_.phase!=fusion_qam::Lifecycle::Phase::Closing) return;
            }
            if(fusionui::IsOpen(*this)) fusionui::Close(*this);
            // Close() is itself deferred. Preserve the FIFO barrier.
            fusion_qam::TryQueueOnce(fusion_qam::QueueTask,[this,session] {
                const bool open=fusionui::IsOpen(*this);
                bool closed=false;
                {
                    std::lock_guard lock(mutex_);
                    closed=state_.finishClose(session,open);
                    if(closed) snapshot_.reset();
                }
                if(open) CloseFailed(session);
                else if(closed&&LoadedGameAvailable()) ObserveEquipment("after host close");
            },failed,abandoned);
        },failed,abandoned);
    }

    void FusionQamBridge::SelectionFailed(const Snapshot& snapshot,bool started,bool report)
    {
        {
            std::lock_guard lock(mutex_);
            state_.failSelection(snapshot.game,snapshot.session,snapshot.revision,started);
        }
        if(report) log::Warn(started?"Fusion QAM attachment callback failed; reload before using QAM.":
            "Fusion QAM attachment request was not queued.");
    }

    void FusionQamBridge::QueueSelection(std::shared_ptr<const Snapshot> snapshot,
        std::uint32_t category, std::uint32_t option)
    {
        {
            std::lock_guard lock(mutex_);
            if (snapshot_ != snapshot || !state_.select(snapshot->game, snapshot->session, snapshot->revision)) return;
        }
        fusion_qam::TryQueueOnce(fusion_qam::QueueTask,[this,snapshot,category,option] {
            ApplySelection(snapshot,category,option);
            std::lock_guard lock(mutex_);
            state_.complete(snapshot->game,snapshot->session,snapshot->revision);
        },[this,snapshot](bool started){SelectionFailed(*snapshot,started);},
            [this,snapshot]{SelectionFailed(*snapshot,false,false);});
    }

    void FusionQamBridge::PublishLive(const Snapshot& previous, std::string message,
        const AttachmentMutationResult* result)
    {
        // Use the original backend's verified result, as Prisma did.
        // On refusal, rebuild read-only UI state rather than leaving stale rows.
        if (!Current(previous)) return;
        if (!MutationAvailable()) { QueueClose(previous.session); return; }
        auto weapon = result ? result->weaponInfo : GetEquippedWeaponInfo();
        const auto prefs = GetQuickMenuPreferences();
        auto menu = result ? result->menu : BuildEcoWeaponMenu_ReadOnly(weapon, prefs.cheatMode, prefs.cheatMode);
        ApplyVisibilityPreferences(menu);
        if (!menu.valid || menu.userHidden || weapon.weapon.formId != previous.weapon.weapon.formId) {
            QueueClose(previous.session);
            return;
        }
        {
            std::lock_guard lock(mutex_);
            if (!state_.current(previous.game, previous.session, previous.revision) ||
                snapshot_.get() != &previous) return;
            ++state_.revision;
            state_.busy = false;
            snapshot_ = std::make_shared<Snapshot>(Snapshot{state_.game, state_.session, state_.revision,
                std::move(weapon), std::move(menu), std::move(message), prefs.cheatMode, false});
        }
    }

    void FusionQamBridge::ApplySelection(const std::shared_ptr<const Snapshot>& snapshot,
        std::uint32_t category, std::uint32_t option)
    {
        const auto* main = RE::Main::GetSingleton();
        if (!main || !fusion_qam::InGameTask() || !Current(*snapshot) ||
            !MutationAvailable() || !fusionui::IsOpen(*this)) return;
        if (GetQuickMenuPreferences().cheatMode != snapshot->cheat) {
            QueueClose(snapshot->session);
            return;
        }
        const auto cat = std::find_if(snapshot->menu.categories.begin(), snapshot->menu.categories.end(),
            [category](const auto& c) { return c.categoryIndex == category; });
        if (cat == snapshot->menu.categories.end() || cat->userHidden || !cat->hasVisibleOptions) return;
        const auto entry = std::find_if(cat->options.begin(), cat->options.end(),
            [option](const auto& o) { return o.optionIndex == option; });
        if (entry == cat->options.end() || entry->userHidden || !entry->isVisible ||
            !entry->isSelectable || !entry->isStructurallyValid || entry->isInstalled ||
            entry->isDefaultApplied) return;
        AttachmentMutationRequest request;
        request.expectedWeaponFormId = snapshot->menu.weapon.formId;
        request.targetOmodFormId = entry->omod.formId;
        request.consumedAttachPointFormId = entry->consumesAttachPoint.formId;
        request.cheatMode = snapshot->cheat;
        // Original F4SE gameplay operations are shared unchanged. Only
        // reject stale Fusion menu requests at the adapter boundary.
        const auto current = [this, &snapshot] {
            return Current(*snapshot) && MutationAvailable() && fusionui::IsOpen(*this);
        };
        ObserveEquipment("before attachment", request.expectedWeaponFormId);
        auto result = ExecuteAttachmentTransaction(request, current,
            [] { return GetQuickMenuPreferences().cheatMode; },
            [this, ticket = snapshot->game] { return GameCurrent(ticket) && LoadedGameAvailable(); });
        if (GameCurrent(snapshot->game) && LoadedGameAvailable())
            ObserveEquipment("after attachment", request.expectedWeaponFormId);
        if (!result.success) {
            log::Warn("Fusion QAM attachment change rejected: " + result.status + " / " + result.message);
            if (result.status == "rollback-failed" || result.status == "prepared-return-cleanup-failed") {
                std::lock_guard lock(mutex_);
                // Latch for the current game even if the host closed QAM.
                if (state_.game == snapshot->game) {
                    state_.latchUnsafe();
                    if (snapshot_ == snapshot) {
                        auto blocked = std::make_shared<Snapshot>(*snapshot);
                        blocked->unsafe = true;
                        blocked->message = "Inventory or weapon restoration could not be verified. Reload the test save.";
                        snapshot_ = std::move(blocked);
                    }
                }
                return;
            }
            PublishLive(*snapshot, result.message);
            return;
        }
        if (!GameCurrent(snapshot->game) || !LoadedGameAvailable()) return;
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* weapon = RE::TESForm::GetFormByID<RE::TESObjectWEAP>(request.expectedWeaponFormId);
        // Same OG refresh routine as the original Prisma path. No new
        // equipment manipulation, flag repair or forced re-equip.
        const bool refreshed = player && weapon && RefreshModifiedEquippedItem(player, weapon);
        if (GameCurrent(snapshot->game) && LoadedGameAvailable()) {
            log::Info(refreshed ? "OG native weapon refresh invoked." :
                "OG native weapon refresh refused; attachment committed.");
            ObserveEquipment("after refresh", request.expectedWeaponFormId);
        }
        if (Current(*snapshot)) {
            if (!refreshed)
                PublishLive(*snapshot,
                    "Attachment applied; switch to another weapon and back if the model does not update.",
                    &result);
            else if (GetQuickMenuPreferences().closeAfterApply) QueueClose(snapshot->session);
            else PublishLive(*snapshot, result.message, &result);
        }
    }

    void FusionQamBridge::Draw(const fusionui::FrameContext& frame)
    {
        const auto snapshot = ReadSnapshot();
        if (!snapshot) {
            // A load invalidated the frame before the host's deferred close.
            // No gameplay actions are exposed here.
            bool retry = false;
            std::uint64_t session;
            {
                std::lock_guard lock(mutex_);
                retry = state_.phase == fusion_qam::Lifecycle::Phase::Open;
                session = state_.session;
            }
            if (retry && frame.focused) {
                bool close = false;
                fusion_qam::SetSurface({frame.width,frame.height},{std::min(400.0F,frame.width*.9F),100.0F});
                fusion_qam::BeginSurfaceStyle();
                if (ImGui::Begin("###K2040_QAM_recovery", nullptr, fusion_qam::kQuickMenuSurfaceFlags)) {
                    ImGui::TextUnformatted("Gameplay state changed. Close Quick Attach.");
                    close = ImGui::Button("Close");
                }
                ImGui::End();
                fusion_qam::EndSurfaceStyle();
                if (close) QueueClose(session);
            }
            return;
        }
        namespace theme = fusionui::modern::theme;
        theme::SetAppearanceClient("K2040_QAM");
        theme::Apply(fusionui::common::UiScale());
        QuickMenuPreferences prefs;
        { std::lock_guard lock(mutex_); prefs=appearancePrefs_; }
        ApplyQamAppearance(prefs);
        fusion_qam::nativeCardFrame=[](ImDrawList* dl,ImVec2 lo,ImVec2 hi,ImU32 fill,ImU32 edge,bool active) {
            // One fill and one border, even in game-themed families.
            // Avoid skin-internal glass or inset strokes bypassing alpha.
            const float round=theme::Round(4.0F);
            dl->AddRectFilled(lo,hi,fill,round);
            dl->AddRect(lo,hi,edge,round,0,active?1.5F:1.0F);
        };
        const auto presentation = presentation_.load();
        const auto layout=fusion_qam::LayoutFor(prefs,presentation);
        const float scale = theme::Scale()*static_cast<float>(layout.scale);
        fusion_qam::menuLayoutScale=scale;
        ImGui::PushFont(QamFont(prefs),theme::BodySize*scale*QamFontScale(prefs));
        std::size_t rows = 0;
        for (const auto& category : snapshot->menu.categories) {
            if (!fusion_qam::Visible(category)) continue;
            rows = std::max(rows, fusion_qam::CountVisibleOptions(category));
        }
        rows = std::max(rows, fusion_qam::CountVisibleCategories(snapshot->menu));
        const ImVec2 viewport{frame.width,frame.height};
        fusion_qam::DisplayLabelFrame labels(snapshot->menu);
        auto size = fusion_qam::SurfaceSize(presentation,scale,viewport,rows,&snapshot->menu);
        bool unsafe,busy;
        {
            std::lock_guard lock(mutex_);
            unsafe=state_.unsafe||snapshot->unsafe;
            busy=state_.busy||unsafe||!state_.current(snapshot->game,snapshot->session,snapshot->revision);
        }
        const bool notice = unsafe || !snapshot->message.empty();
        if (notice) size.y = std::min(viewport.y*.96F,size.y+ImGui::GetTextLineHeightWithSpacing()*2.5F);
        fusion_qam::SetSurface(viewport,size,static_cast<float>(layout.positionX),static_cast<float>(layout.positionY));
        fusion_qam::BeginSurfaceStyle();
        if (drawnSession_ != snapshot->session) {
            drawnSession_ = snapshot->session;
            selectedCategory_.reset();
            horizontalCursor_ = {};
            backArmed_ = false;
            openerArmed_ = false;
        }
        if (ImGui::Begin("###K2040_QAM_surface", nullptr, fusion_qam::kQuickMenuSurfaceFlags)) {
            // Status is a small standalone notice only when necessary,
            // not permanent window chrome around the menu.
            if (unsafe) ImGui::TextWrapped("Close Quick Attach and reload your test save without saving.");
            if (!snapshot->message.empty()) ImGui::TextWrapped("%s", snapshot->message.c_str());
            ImGui::BeginDisabled(!frame.focused || busy);
            fusion_qam::DrawQuickMenuLayout(presentation, snapshot->menu, snapshot->cheat,
                selectedCategory_, horizontalCursor_, [&](std::uint32_t category, std::uint32_t option) {
                    QueueSelection(snapshot, category, option);
                });
            ImGui::EndDisabled();
        }
        ImGui::End();
        fusion_qam::EndSurfaceStyle();
        ImGui::PopFont();
        if (!ImGui::IsKeyDown(ImGuiKey_Escape) && !ImGui::IsKeyDown(ImGuiKey_GamepadFaceRight))
            backArmed_ = true;
        if (!FusionOpenerDownInMenu()) openerArmed_ = true;
        if (frame.focused && ((backArmed_ &&
            (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))) ||
            (openerArmed_ && FusionOpenerPressedInMenu())))
            QueueClose(snapshot->session);
    }

    void FusionQamBridge::SettingsClient::OnFocusChanged(bool focused)
    {
        std::uint64_t ticket;
        {
            std::lock_guard lock(owner_.mutex_);
            if (!owner_.state_.settingsFocus(focused,page_)) return;
            ticket = owner_.state_.game;
        }
        if(focused) fusion_qam::TryQueueOnce(fusion_qam::QueueTask,[this,ticket] {
            (void)owner_.ValidateReadyGame(ticket);
        },[](bool){log::Warn("Fusion QAM settings validation request failed.");});
    }

    void FusionQamBridge::SettingsClient::SaveBinding(std::string value, bool pad,
        std::uint64_t game, std::uint64_t ticket)
    {
        if (!pad) {
            if(!gameplay_keys::Valid(value)) {
                PublishSettingsSaved(game,ticket,false);
                return;
            }
            SavePreferenceEdit([value=std::move(value)](auto& prefs){prefs.quickMenuHotkey=value;},
                game,ticket,[](const auto& before,const auto& after){return before.quickMenuHotkey==after.quickMenuHotkey;});
            return;
        }
        QueuePendingSettings(game,ticket,[this,value=std::move(value),game,ticket] {
            auto& owner=owner_;
            bool saved=false;
            if(CurrentSettings(game,ticket)&&owner.ValidateReadyGame(game)&&CurrentSettings(game,ticket)&&
                GetUserSettingsDiagnostics().saveAllowed) {
                saved=SetControllerShortcut("quick",value);
                owner.SyncSettings();
            }
            if(!saved) log::Warn("Fusion QAM shortcut not saved: invalid, conflicting or settings unavailable.");
            PublishSettingsSaved(game,ticket,saved);
        });
    }

    bool FusionQamBridge::SettingsClient::SavePreferenceEdit(
        PreferenceEdit edit,std::uint64_t game,std::uint64_t ticket,PreferenceNoChange unchanged)
    {
        return QueuePendingSettings(game,ticket,[this,edit=std::move(edit),unchanged=std::move(unchanged),game,ticket] {
            auto& owner=owner_;
            bool saved=false;
            if(CurrentSettings(game,ticket)&&owner.ValidateReadyGame(game)&&CurrentSettings(game,ticket)&&
                GetUserSettingsDiagnostics().saveAllowed) {
                const auto previous=GetQuickMenuPreferences();
                auto prefs=previous;
                edit(prefs);
                if(SetQuickMenuPreferences(prefs)) {
                    saved=SaveUserPreferences();
                    if(!saved) SetQuickMenuPreferences(previous);
                } else saved=!unchanged||unchanged(previous,prefs);
                owner.SyncSettings();
            }
            PublishSettingsSaved(game,ticket,saved);
        });
    }

    void FusionQamBridge::SettingsClient::DrawAppearance(const fusionui::FrameContext& frame,
        bool canEdit,std::uint64_t game,std::uint64_t ticket)
    {
        (void)frame;
        QuickMenuPreferences saved;
        { std::lock_guard lock(owner_.mutex_); saved=owner_.appearancePrefs_; }
        if(appearanceTicket_!=ticket || !appearanceDraft_) {
            appearanceDraft_=saved; appearanceTicket_=ticket;
            appearanceDirty_=appearanceSaving_=false;
            selectedTheme_.reset(); themeName_.fill(0);
        }
        if(appearanceSaving_&&!owner_.settingsPending_.load()) {
            appearanceSaving_=false;
            if(!owner_.settingsSaveFailed_.load()) {appearanceDraft_=saved;appearanceDirty_=false;}
        }
        if(!appearanceDirty_&&!appearanceSaving_) appearanceDraft_=saved;
        auto& prefs=*appearanceDraft_;
        const auto mode=fusion_qam::ParsePresentation(saved.presentation);
        bool showNames=fusionui::SettingsMatches("Simplify attachment names","Remove redundant category names; full names remain in tooltips.");
        bool showDensity=fusionui::SettingsMatches("Menu density","Compact, Comfortable or Spacious padding.");
        bool showScale=fusionui::SettingsMatches("Menu scale","Scale and position for the selected layout.");
        bool showOpacity=fusionui::SettingsMatches("Opacity","Independent background opacity and foreground opacity; follow Fusion or override.");
        bool showAdvanced=fusionui::SettingsMatches("Advanced appearance","Follow Fusion or customize QAM colors, font and saved themes.");
        if(!showNames&&!showDensity&&!showScale&&!showOpacity&&!showAdvanced) return;
        ImGui::BeginDisabled(!canEdit||appearanceSaving_);
        if(showNames&&ImGui::Checkbox("Simplify attachment names",&prefs.shortenClockLabels)) appearanceDirty_=true;
        if(showDensity&&ImGui::BeginCombo("Menu density",prefs.menuDensity=="spacious"?"Spacious":prefs.menuDensity=="comfortable"?"Comfortable":"Compact")) {
            for(const auto* value:{"compact","comfortable","spacious"}) {
                const char* label=std::string_view(value)=="compact"?"Compact":std::string_view(value)=="comfortable"?"Comfortable":"Spacious";
                if(ImGui::Selectable(label,prefs.menuDensity==value)) {prefs.menuDensity=value;appearanceDirty_=true;}
            }
            ImGui::EndCombo();
        }
        auto& layout=fusion_qam::LayoutFor(prefs,mode);
        const auto slider=[&](const char* label,double& current,float low,float high) {
            float value=static_cast<float>(current);
            if(ImGui::SliderFloat(label,&value,low,high,"%.2f")) {
                current=std::round(static_cast<double>(value)*100.0)/100.0;
                appearanceDirty_=true;
            }
        };
        if(showScale) {
            ImGui::PushID(fusion_qam::PresentationName(mode));
            slider("Menu scale",layout.scale,.5F,1.5F);
            slider("Horizontal position",layout.positionX,.05F,.95F);
            slider("Vertical position",layout.positionY,.05F,.95F);
            if(ImGui::Button("Reset layout")) {layout={};appearanceDirty_=true;}
            ImGui::PopID();
        }
        if(showOpacity) {
            const auto opacity=[&](const char* label,bool& own,double& value,float inherited) {
                ImGui::PushID(label);
                bool follow=!own;
                if(ImGui::Checkbox("Follow Fusion",&follow)) {own=!follow;appearanceDirty_=true;}
                float percent=100.0F*(own?static_cast<float>(value):inherited);
                ImGui::BeginDisabled(!own);
                if(ImGui::SliderFloat(label,&percent,0.0F,100.0F,"%.0f%%")) {
                    value=std::round(percent)/100.0;appearanceDirty_=true;
                }
                ImGui::EndDisabled();
                ImGui::PopID();
            };
            opacity("Background opacity",prefs.fusionOwnBackgroundOpacity,prefs.fusionBackgroundOpacity,
                theme::CurrentAppearance().backgroundOpacity);
            opacity("Foreground opacity",prefs.fusionOwnForegroundOpacity,prefs.fusionForegroundOpacity,1.0F);
        }
        if(showAdvanced&&ImGui::CollapsingHeader("Advanced appearance")) {
            if(ImGui::Checkbox("Customize QAM appearance",&prefs.fusionCustomAppearance)) appearanceDirty_=true;
            if(!prefs.fusionCustomAppearance) ImGui::TextDisabled("Following Fusion appearance.");
            else {
                auto color=[&](const char* label,std::string& current) {
                    const auto rgb=std::stoul(current.substr(1),nullptr,16);
                    float channels[3]={static_cast<float>((rgb>>16)&255)/255,static_cast<float>((rgb>>8)&255)/255,static_cast<float>(rgb&255)/255};
                    if(ImGui::ColorEdit3(label,channels,ImGuiColorEditFlags_NoInputs)) {
                        char value[8];
                        std::snprintf(value,sizeof(value),"#%02x%02x%02x",
                            static_cast<unsigned>(std::clamp(channels[0],0.0F,1.0F)*255+.5F),
                            static_cast<unsigned>(std::clamp(channels[1],0.0F,1.0F)*255+.5F),
                            static_cast<unsigned>(std::clamp(channels[2],0.0F,1.0F)*255+.5F));
                        current=value;appearanceDirty_=true;
                    }
                };
                color("Main color",prefs.customText);
                color("Highlight color",prefs.customAccent);
                color("Background color",prefs.customPanel);
                if(ImGui::Checkbox("Automatic installed color",&prefs.fusionAutomaticInstalled)) appearanceDirty_=true;
                if(!prefs.fusionAutomaticInstalled) color("Installed color",prefs.customInstalled);
                if(ImGui::BeginCombo("Font family",prefs.fusionFont=="automatic"?"Automatic":prefs.fusionFont.c_str())) {
                    if(ImGui::Selectable("Automatic",prefs.fusionFont=="automatic")) {prefs.fusionFont="automatic";appearanceDirty_=true;}
                    std::vector<std::string> seen;
                    for(auto* font:ImGui::GetIO().Fonts->Fonts) {
                        if(!font) continue;
                        const std::string name=font->GetDebugName();
                        if(name.empty()||name=="<unknown>"||name.size()>128||std::find(seen.begin(),seen.end(),name)!=seen.end()) continue;
                        seen.push_back(name);
                        if(ImGui::Selectable(name.c_str(),prefs.fusionFont==name)) {prefs.fusionFont=name;appearanceDirty_=true;}
                    }
                    ImGui::EndCombo();
                }
                slider("Font size",prefs.fusionFontScale,.7F,1.6F);
                if(ImGui::Button("Follow Fusion defaults")) {prefs.fusionCustomAppearance=false;prefs.fusionAutomaticInstalled=true;prefs.fusionFont="automatic";prefs.fusionFontScale=1.0;appearanceDirty_=true;}
            }
            ImGui::SeparatorText("Custom themes");
            auto profiles=fusion_qam::DecodeProfiles(prefs.fusionThemeProfiles);
            if(!profiles) ImGui::TextWrapped("Saved theme data could not be read. Existing data is preserved.");
            else {
                const auto findProfile=[&](const std::string& name){
                    return std::find_if(profiles->begin(),profiles->end(),[&](const auto& t){
                        return fusion_qam::LowerAscii(t.name)==fusion_qam::LowerAscii(name);});
                };
                if(ImGui::BeginCombo("Saved theme",selectedTheme_?selectedTheme_->c_str():"Select a theme")) {
                    for(const auto& t:*profiles)
                        if(ImGui::Selectable(t.name.c_str(),selectedTheme_==t.name)) {
                            selectedTheme_=t.name;
                            std::snprintf(themeName_.data(),themeName_.size(),"%s",t.name.c_str());
                        }
                    ImGui::EndCombo();
                }
                const auto selected=selectedTheme_?findProfile(*selectedTheme_):profiles->end();
                if(selected!=profiles->end()) {
                    if(ImGui::Button("Load theme")) {fusion_qam::CopyAppearance(prefs,selected->prefs);appearanceDirty_=true;}
                    ImGui::SameLine();
                    if(ImGui::Button("Delete selected theme")) ImGui::OpenPopup("Delete theme?");
                    if(ImGui::BeginPopupModal("Delete theme?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
                        ImGui::TextUnformatted("Remove this saved theme?");
                        if(ImGui::Button("Delete")) {
                            profiles->erase(selected);prefs.fusionThemeProfiles=fusion_qam::EncodeProfiles(*profiles);
                            selectedTheme_.reset();appearanceDirty_=true;ImGui::CloseCurrentPopup();
                        }
                        ImGui::SameLine();if(ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
                        ImGui::EndPopup();
                    }
                }
                ImGui::InputText("Theme name",themeName_.data(),themeName_.size());
                const std::string name=themeName_.data();
                const bool valid=fusion_qam::ValidProfileName(name);
                auto existing=findProfile(name);
                ImGui::BeginDisabled(!valid||(existing==profiles->end()&&profiles->size()>=24));
                if(ImGui::Button(existing==profiles->end()?"Save new theme":"Update named theme")) {
                    fusion_qam::AppearanceProfile profile{name,{}};
                    fusion_qam::CopyAppearance(profile.prefs,prefs);
                    if(existing==profiles->end()) profiles->push_back(std::move(profile));
                    else *existing=std::move(profile);
                    prefs.fusionThemeProfiles=fusion_qam::EncodeProfiles(*profiles);
                    selectedTheme_=name;appearanceDirty_=true;
                }
                ImGui::EndDisabled();
                const auto renameTarget=selectedTheme_?findProfile(*selectedTheme_):profiles->end();
                ImGui::BeginDisabled(!valid||renameTarget==profiles->end()||findProfile(name)!=profiles->end());
                if(ImGui::Button("Rename selected theme") && renameTarget!=profiles->end()) {
                    renameTarget->name=name;prefs.fusionThemeProfiles=fusion_qam::EncodeProfiles(*profiles);
                    selectedTheme_=name;appearanceDirty_=true;
                }
                ImGui::EndDisabled();
            }
        }
        ImGui::SeparatorText("Appearance preview");
        // Render-only sample. This never accesses the live weapon or
        // dispatches an attachment action, even if a preview card is clicked.
        const auto oldPalette=fusion_qam::palette;
        const auto oldPainter=fusion_qam::nativeCardFrame;
        const auto oldDensity=fusion_qam::densityFactor;
        const auto oldShorten=fusion_qam::shortenNames;
        ApplyQamAppearance(prefs);
        fusion_qam::nativeCardFrame=nullptr;
        ImGui::PushFont(QamFont(prefs),theme::BodySize*theme::Scale()*static_cast<float>(layout.scale)*QamFontScale(prefs));
        const float u=fusion_qam::CardUnit();
        const float sampleWidth=std::min(ImGui::GetContentRegionAvail().x,144*u);
        fusion_qam::QuickMenuCard("###preview_category","Receiver",{sampleWidth,fusion_qam::RowCardHeight(true)},true,false,true,true);
        fusion_qam::QuickMenuCard("###preview_installed",fusion_qam::SimplifyLabel("Standard Receiver","Receiver",prefs.shortenClockLabels),
            {sampleWidth,fusion_qam::RowCardHeight(false)},false,true,false,false);
        fusion_qam::QuickMenuCard("###preview_option",fusion_qam::SimplifyLabel("Light Receiver","Receiver",prefs.shortenClockLabels),
            {sampleWidth,fusion_qam::RowCardHeight(false)},false,false,true,false);
        ImGui::PopFont();
        fusion_qam::palette=oldPalette;fusion_qam::nativeCardFrame=oldPainter;
        fusion_qam::densityFactor=oldDensity;fusion_qam::shortenNames=oldShorten;
        ImGui::BeginDisabled(!appearanceDirty_);
        if(ImGui::Button("Apply appearance")) {
            const auto draft=prefs;
            appearanceSaving_=SavePreferenceEdit([draft](auto& p){
                fusion_qam::CopyAppearance(p,draft);
                p.fusionThemeProfiles=draft.fusionThemeProfiles;
            },game,ticket);
        }
        ImGui::SameLine();
        if(ImGui::Button("Discard changes")) {appearanceDraft_=saved;appearanceDirty_=false;selectedTheme_.reset();}
        ImGui::EndDisabled();
        ImGui::EndDisabled();
    }

    void FusionQamBridge::SettingsClient::Draw(const fusionui::FrameContext& frame)
    {
        auto& owner = owner_;
        std::uint64_t game, ticket;
        bool editable;
        {
            std::lock_guard lock(owner.mutex_);
            game = owner.state_.game;
            ticket = owner.state_.settings;
            editable = owner.state_.eligible && owner.state_.settingsPage == page_;
        }
        const auto canEditNow = [&] {
            return frame.focused && editable && owner.settingsWritable_.load() &&
                !owner.settingsPending_.load();
        };
        if (page_ == fusion_qam::Lifecycle::SettingsPage::Builder) {
            DrawBuilder(canEditNow(),game,ticket);
            return;
        }
        const auto checkbox = [&](const char* label, const char* help, bool cheat) {
            if (!fusionui::SettingsMatches(label, help)) return;
            bool value = cheat ? owner.cheatMode_.load() : owner.closeAfterApply_.load();
            ImGui::BeginDisabled(!canEditNow());
            const bool changed = ImGui::Checkbox(label, &value);
            ImGui::EndDisabled();
            if(!changed) return;
            SavePreferenceEdit([value,cheat](auto& prefs){
                (cheat?prefs.cheatMode:prefs.closeAfterApply)=value;
            },game,ticket,[cheat](const auto& before,const auto& after){
                return cheat?before.cheatMode==after.cheatMode:before.closeAfterApply==after.closeAfterApply;
            });
        };
        checkbox("Close after applying an attachment", "Close Quick Attach after a successful attachment change.", false);
        checkbox("Cheat mode (experimental)", "Use attachments without consuming loose mods; compatibility checks remain active.", true);
        const bool canEdit = canEditNow();
        if (fusionui::SettingsMatches("Menu layout", "Choose Cascade, Horizontal Bar, Radial, Compact Hybrid, Orbit or Clock.")) {
            const auto current = owner.presentation_.load();
            const auto* label = fusion_qam::PresentationLabel(current);
            ImGui::BeginDisabled(!canEdit);
            std::optional<fusion_qam::Presentation> chosen;
            if (ImGui::BeginCombo("Menu layout", label)) {
                for (const auto choice : {fusion_qam::Presentation::Cascade,
                    fusion_qam::Presentation::Horizontal, fusion_qam::Presentation::Radial,
                    fusion_qam::Presentation::Hybrid, fusion_qam::Presentation::Orbit,
                    fusion_qam::Presentation::Clock}) {
                    if (ImGui::Selectable(fusion_qam::PresentationLabel(choice), choice == current))
                        chosen = choice;
                }
                ImGui::EndCombo();
            }
            ImGui::EndDisabled();
            if(chosen && *chosen!=current)
                SavePreferenceEdit([choice=*chosen](auto& prefs){prefs.presentation=fusion_qam::PresentationName(choice);},
                    game,ticket,[](const auto& before,const auto& after){return before.presentation==after.presentation;});
        }
        DrawAppearance(frame,canEditNow(),game,ticket);
        const bool canCapture=canEditNow();
        if (editTicket_ != ticket || !canCapture) {
            capture_ = Capture::Idle;
            keyboardArmed_ = false;
            padCapture_ = {};
            captureError_.clear();
            editTicket_ = ticket;
        }
        const auto [keyboard, controller] = FusionBindingValues();
        auto bindingButton = [&](const char* label, const char* help, const std::string& value, bool pad) {
            if (!fusionui::SettingsMatches(label, help)) return;
            ImGui::PushID(label);
            ImGui::TextUnformatted(label);
            ImGui::BeginDisabled(!canCapture || capture_ != Capture::Idle);
            const auto buttonLabel = value + "###capture";
            if (ImGui::Button(buttonLabel.c_str(), ImVec2(200 * fusionui::common::UiScale(), 0))) {
                capture_ = pad ? Capture::Controller : Capture::Keyboard;
                keyboardArmed_ = false;
                padCapture_ = {};
                captureError_.clear();
            }
            ImGui::SameLine();
            if (ImGui::Button("Unbind")) SaveBinding(pad ? "None" : "Unbound", pad, game, ticket);
            ImGui::SameLine();
            if (ImGui::Button("Default")) SaveBinding(pad ? "None" : gameplay_keys::kQuickDefault, pad, game, ticket);
            ImGui::EndDisabled();
            ImGui::TextDisabled("%s", help);
            ImGui::PopID();
        };
        // Open and draw the capture popup at the same ID scope; the shared
        // settings host suppresses its Back action while a popup is open.
        // Each button has its own ID, but the popup is common to the page.
        const auto captureBefore = capture_;
        bindingButton("Keyboard shortcut", "Click, then press a key or modifier combination.", keyboard, false);
        bindingButton("Controller shortcut", "Click, then press a button or hold one and press another.", controller, true);
        if (captureBefore == Capture::Idle && capture_ != Capture::Idle)
            ImGui::OpenPopup("Set shortcut###qam_capture");
        if (ImGui::BeginPopupModal("Set shortcut###qam_capture", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            std::optional<std::string> selected;
            bool cancel = !canCapture || capture_ == Capture::Idle || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
            const bool pad = capture_ == Capture::Controller;
            if (pad) {
                ImGui::TextUnformatted("Press a controller button, or hold one and press another.");
                ImGui::TextUnformatted("Release all buttons to save. Esc cancels.");
                constexpr std::array keys{ImGuiKey_GamepadFaceDown, ImGuiKey_GamepadFaceRight,
                    ImGuiKey_GamepadFaceLeft, ImGuiKey_GamepadFaceUp,
                    ImGuiKey_GamepadL1, ImGuiKey_GamepadR1, ImGuiKey_GamepadL2, ImGuiKey_GamepadR2,
                    ImGuiKey_GamepadBack, ImGuiKey_GamepadStart, ImGuiKey_GamepadL3, ImGuiKey_GamepadR3,
                    ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadDpadRight};
                std::uint32_t down = 0;
                for (std::size_t i = 0; i < keys.size(); ++i)
                    if (ImGui::IsKeyDown(keys[i])) down |= 1u << i;
                if (!cancel) selected = padCapture_.step(down);
                if (padCapture_.invalid) ImGui::TextUnformatted("Use one button, or hold one before pressing a second.");
            } else if (capture_ == Capture::Keyboard) {
                ImGui::TextUnformatted("Press the key or key combination you want to use.");
                ImGui::TextUnformatted("Esc cancels. Backspace or Delete unbinds.");
                const auto& io = ImGui::GetIO();
                const unsigned mods = (io.KeyShift?1u:0u) | (io.KeyCtrl?2u:0u) | (io.KeyAlt?4u:0u);
                bool down = mods != 0 || ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown) ||
                    ImGui::IsKeyDown(ImGuiKey_GamepadFaceRight) || ImGui::IsMouseDown(0) ||
                    ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_Space) ||
                    ImGui::IsKeyDown(ImGuiKey_Backspace) || ImGui::IsKeyDown(ImGuiKey_Delete);
                unsigned pressed = 0;
                const auto check = [&](ImGuiKey key, unsigned code) {
                    down = down || ImGui::IsKeyDown(key);
                    if (ImGui::IsKeyPressed(key, false)) pressed = code;
                };
                for (unsigned i = 0; i < 26; ++i) check(static_cast<ImGuiKey>(ImGuiKey_A+i), 'A'+i);
                for (unsigned i = 0; i < 10; ++i) check(static_cast<ImGuiKey>(ImGuiKey_0+i), '0'+i);
                for (unsigned i = 0; i < 12; ++i) check(static_cast<ImGuiKey>(ImGuiKey_F1+i), VK_F1+i);
                for (const auto& oem : gameplay_keys::OemKeys) {
                    const auto key = static_cast<ImGuiKey>(
                        FusionImGuiKeyForVirtualKey(oem.virtualKey));
                    check(key, oem.virtualKey);
                }
                for (int i = 2; i < 5; ++i) {
                    down = down || ImGui::IsMouseDown(i);
                    if (ImGui::IsMouseClicked(i, false)) pressed = 256+i;
                }
                if (!keyboardArmed_) {
                    if (!down) keyboardArmed_ = true;
                } else if (!cancel) {
                    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false) || ImGui::IsKeyPressed(ImGuiKey_Delete, false))
                        selected = "Unbound";
                    else if (pressed) {
                        selected = fusion_qam::KeyboardChord(pressed, mods);
                        if (!selected) captureError_ = "That shortcut is reserved or unsupported.";
                    }
                }
            }
            if (!captureError_.empty()) ImGui::TextWrapped("%s", captureError_.c_str());
            // A mouse-only cancel avoids binding a controller confirmation
            // button to the popup's own cancel control.
            ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
            if (ImGui::Button("Cancel")) cancel = true;
            ImGui::PopItemFlag();
            if (cancel || selected) {
                if (!cancel) SaveBinding(*selected, pad, game, ticket);
                capture_ = Capture::Idle;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        } else if (capture_ != Capture::Idle) capture_ = Capture::Idle;
        if (owner.settingsSaveFailed_.load()) ImGui::TextUnformatted("Could not save setting. Check that the game is loaded and the value is valid.");
        if (!owner.settingsWritable_.load()) ImGui::TextUnformatted("Load a game to edit settings.");
    }
}
