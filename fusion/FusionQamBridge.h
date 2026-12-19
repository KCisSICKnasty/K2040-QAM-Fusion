#pragma once

#include <fusionui/FusionUI.h>
#include "RuntimeState.h"
#include "FusionLifecycle.h"
#include "FusionTaskQueue.h"
#include "BuilderPolicy.h"
#include "ShortcutCapturePolicy.h"
#include "QuickMenuLayoutPolicy.h"
#include "UserSettings.h"
#include <functional>

#include <atomic>
#include <array>
#include <memory>
#include <mutex>
#include <unordered_set>

namespace k2040
{
    class FusionQamBridge final : public fusionui::Client
    {
    public:
        bool Initialize();
        std::uint64_t InvalidateGame();
        void AllowGame(std::uint64_t ticket);
        std::uint64_t GameTicket() const;
        bool QueueOpen();
        void CloseForHostTransition();
        void Draw(const fusionui::FrameContext&) override;
        void OnFocusChanged(bool focused) override;

    private:
        struct Snapshot {
            std::uint64_t game{}, session{}, revision{};
            EquippedWeaponInfo weapon;
            EcoWeaponMenu menu;
            std::string message;
            bool cheat{}, unsafe{};
        };
        class SettingsClient final : public fusionui::Client {
        public:
            SettingsClient(FusionQamBridge& owner, fusion_qam::Lifecycle::SettingsPage page)
                : owner_(owner), page_(page) {}
            void Draw(const fusionui::FrameContext&) override;
            void OnFocusChanged(bool focused) override;
        private:
            FusionQamBridge& owner_;
            const fusion_qam::Lifecycle::SettingsPage page_;
            std::uint64_t editTicket_ = ~std::uint64_t{0};
            enum class Capture { Idle, Keyboard, Controller };
            Capture capture_ = Capture::Idle;
            bool keyboardArmed_ = false;
            fusion_qam::PadCapture padCapture_;
            std::string captureError_;
            std::optional<QuickMenuPreferences> appearanceDraft_;
            std::uint64_t appearanceTicket_=~std::uint64_t{0};
            bool appearanceDirty_=false;
            bool appearanceSaving_=false;
            std::array<char,65> themeName_{};
            std::optional<std::string> selectedTheme_;
            struct BuilderView {
                std::uint64_t game{},ticket{},generation{};
                EcoWeaponMenu menu;
                AuthoredMenuOverride source=AuthoredMenuOverride::Inherit;
                BracketedTextOverride brackets=BracketedTextOverride::Inherit;
                bool unsafeSwaps=false;
                WeaponMenuProfileCatalog profiles;
                std::string message;
                std::unordered_set<std::uint32_t> hiddenCategories;
                std::unordered_set<std::uint32_t> hiddenOptions;
            };
            using BuilderEdit=std::function<bool(EcoWeaponMenu&,std::string&)>;
            std::shared_ptr<const BuilderView> builder_; // guarded by owner mutex
            std::shared_ptr<const BuilderView> builderRendered_; // render-thread selection identity
            std::uint64_t builderRequested_=~std::uint64_t{0}; // render thread only
            std::optional<std::uint32_t> builderCategory_;
            std::optional<fusion_qam::BuilderRowKey> builderAttachment_;
            std::string builderProfile_;
            std::uint64_t builderGeneration_=0; // render-thread request identity
            std::optional<fusion_qam::BuilderRowKey> builderRename_;
            std::uint64_t builderRenameGeneration_=0;
            bool builderRenameFocus_=false;
            std::array<char,fusion_qam::BuilderLabelLimit+1> builderName_{};
            void DrawBuilder(bool canEdit,std::uint64_t game,std::uint64_t ticket);
            bool QueueBuilder(std::uint64_t game,std::uint64_t ticket,
                std::shared_ptr<const BuilderView> expected={},BuilderEdit edit={});
            bool CurrentSettings(std::uint64_t game,std::uint64_t ticket) const {
                std::lock_guard lock(owner_.mutex_);
                return owner_.state_.settingsPage==page_ && owner_.state_.settingsCurrent(game,ticket);
            }
            void PublishSettingsSaved(std::uint64_t game,std::uint64_t ticket,bool saved) {
                std::lock_guard lock(owner_.mutex_);
                if(owner_.state_.settingsPage==page_ && owner_.state_.settingsCurrent(game,ticket))
                    owner_.settingsSaveFailed_.store(!saved);
            }
            bool QueuePendingSettings(std::uint64_t game,std::uint64_t ticket,std::function<void()> task) {
                return fusion_qam::TryQueueExclusiveTask(owner_.settingsPending_,fusion_qam::QueueTask,
                    std::move(task),[this,game,ticket]{PublishSettingsSaved(game,ticket,false);});
            }
            using PreferenceEdit=std::function<void(QuickMenuPreferences&)>;
            using PreferenceNoChange=std::function<bool(const QuickMenuPreferences&,const QuickMenuPreferences&)>;
            bool SavePreferenceEdit(PreferenceEdit edit,std::uint64_t game,std::uint64_t ticket,
                PreferenceNoChange unchanged={});
            void DrawAppearance(const fusionui::FrameContext&,bool canEdit,std::uint64_t game,std::uint64_t ticket);
            void SaveBinding(std::string value, bool pad, std::uint64_t game, std::uint64_t ticket);
        };
        bool GameplayAvailable() const;
        std::string GameplayBlockedReason() const;
        std::string InputMenuBlockedReason() const;
        bool LoadedGameAvailable() const;
        void OpenOnGameThread(std::uint64_t ticket, std::uint64_t revision);
        std::shared_ptr<const Snapshot> ReadSnapshot() const;
        bool Current(const Snapshot&) const;
        void QueueClose(std::uint64_t session);
        void ScheduleClose(std::uint64_t session);
        void CloseFailed(std::uint64_t session,bool report=true);
        void SelectionFailed(const Snapshot&,bool started,bool report=true);
        bool MutationAvailable() const;
        void QueueSelection(std::shared_ptr<const Snapshot>, std::uint32_t category, std::uint32_t option);
        void ApplySelection(const std::shared_ptr<const Snapshot>&, std::uint32_t category, std::uint32_t option);
        void PublishLive(const Snapshot&, std::string message, const AttachmentMutationResult* result = nullptr);
        void SyncSettings();
        bool GameCurrent(std::uint64_t ticket) const;
        bool ValidateReadyGame(std::uint64_t ticket);
        std::uint64_t validatedGame_ = ~std::uint64_t{0}; // serialized task queue only

        SettingsClient settings_{*this,fusion_qam::Lifecycle::SettingsPage::General};
        SettingsClient builderSettings_{*this,fusion_qam::Lifecycle::SettingsPage::Builder};
        mutable std::mutex mutex_;
        fusion_qam::Lifecycle state_;
        std::shared_ptr<const Snapshot> snapshot_;
        QuickMenuPreferences appearancePrefs_; // published under mutex_
        std::atomic_bool registered_{false};
        std::atomic_bool closeAfterApply_{false}, cheatMode_{false}, settingsWritable_{false};
        std::atomic_bool settingsPending_{false}, settingsSaveFailed_{false};
        std::atomic<fusion_qam::Presentation> presentation_{fusion_qam::Presentation::Cascade};
        std::optional<std::uint32_t> selectedCategory_; // render thread only
        fusion_qam::HorizontalCursor horizontalCursor_; // render thread only
        bool registeredMenu_ = false, registeredSettings_ = false, registeredBuilder_ = false;
        bool backArmed_ = false, openerArmed_ = false; // render thread only
        std::uint64_t drawnSession_ = 0; // render thread only
    };
    FusionQamBridge& GetFusionQamBridge();
}
