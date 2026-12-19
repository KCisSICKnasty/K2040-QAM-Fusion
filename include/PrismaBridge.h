#pragma once

#include <atomic>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "RuntimeState.h"

#include "PrismaUI_F4_API.h"

namespace k2040
{
    class PrismaBridge
    {
    public:
        bool Initialize();
        void EnsureDockRegistration();
        bool IsAvailable() const;
        bool CanOpenFromHotkey() const;
        bool BeginOpenFromHotkey();
        bool IsMenuFocused() const;
        bool IsMenuBuilderOpen() const;
        bool IsControllerInputActive() const;
        void OnControllerStickSector(int sector);

        void OpenMenu(const EquippedWeaponInfo& weaponInfo, const EcoWeaponMenu& menu);
        void OpenMenuBuilder(const EquippedWeaponInfo& weaponInfo, const EcoWeaponMenu& menu);
        // Called on the F4SE game thread by the optional unified settings hub.
        bool ApplyUnifiedTheme(std::string_view theme);
        void CloseMenu();
        void CloseMenuForSwitch();
        void ResetForGameTransition(const char* reason);

        // Browser callbacks capture these immutable counters before queuing;
        // mutable menu data and preference changes belong to the game thread.
        std::uint64_t MenuGeneration() const noexcept { return menuGeneration_.load(std::memory_order_acquire); }
        using BrowserRequest = void (PrismaBridge::*)(const char*);
        void QueueBrowserRequest(BrowserRequest handler, const char* argument);
        void OnDomReady(PrismaView view);
        void OnCloseRequested(const char* argument);
        void OnHotkeyActionRequested(const char* argument);
        void OnOptionPreviewRequested(const char* argument);
        void OnBuilderChangeRequested(const char* argument);
        void OnPauseHoldClosed();

    private:
        enum class ViewMode
        {
            QuickMenu,
            MenuBuilder,
        };

        PRISMA_UI_API::IVPrismaUI10* api_ = nullptr;
        PRISMA_UI_API::IVPrismaUI12* controllerApi_ = nullptr;
        PrismaView menuView_ = 0;
        // Captured from Fallout 4 controls on the game thread at menu open,
        // never queried from Prisma's asynchronous DOM-ready callback.
        std::string controllerConfirmButton_ = "A";
        std::string controllerCancelButton_ = "B";
        std::array<std::string,4> controllerDirections_{"DUp","DDown","DLeft","DRight"};

        std::string unifiedTheme_; // empty until hub provides an effective theme
        bool pendingPayload_ = false;
        bool pendingFocus_ = false;
        bool viewDomReady_ = false;
        bool menuOpen_ = false;
        std::atomic_bool controllerInputActive_ = false;
        bool weaponDrawStateCaptured_ = false;
        bool weaponWasDrawnBeforeOpen_ = false;
        bool menuOpenedInFirstPerson_ = false;
        bool firstPersonGeometryWasHiddenBeforeOpen_ = false;
        bool cursorFallbackRegistered_ = false;
        std::atomic_bool pendingFirstPersonPresentationRefresh_ = false;
        std::atomic_bool attachmentMutationPending_ = false;
        ViewMode viewMode_ = ViewMode::QuickMenu;

        std::string lastPayload_;
        std::string builderProfileStatus_;
        std::string builderProfileMessage_;
        std::string builderProfileFileName_;
        EquippedWeaponInfo currentWeaponInfo_;
        // One latest verified stack per active session. AE re-equips only after
        // the Quick Menu is closed and the engine returns to the game thread.
        std::optional<EquippedWeaponInfo> pendingAEReequipInfo_;
        std::atomic<std::uint64_t> menuGeneration_{0};
        std::atomic<std::uint64_t> payloadRevision_{0};
        EcoWeaponMenu currentMenu_;

        std::string BuildMenuPayload(const EquippedWeaponInfo& weaponInfo, const EcoWeaponMenu& menu) const;

        void CreateMenuViewIfNeeded();
        void BindControllerActions();
        void CaptureControllerButtonMapping();
        void OpenView(const EquippedWeaponInfo& weaponInfo, const EcoWeaponMenu& menu, ViewMode mode);
        void CloseMenuInternal(bool preserveGameplayIsolation);
        void RefreshBuilderPayload(bool rebuildMenu = false);
        void PushPayloadToView();
        void FocusAndShowMenuView();
        void CaptureWeaponPresentationState();
        void PrepareFirstPersonPresentationRestore();
        void CompleteFirstPersonPresentationRestore(const char* reason);
        void EnsureMenuCursorAfterFocus(std::uint32_t ownerCountBeforeFocus);
        void UnregisterMenuCursorFallback();
        void BeginAttachmentMutation(
            std::string selectionKey,
            AttachmentMutationRequest request);
        void CompleteAttachmentMutation(
            std::string selectionKey,
            const AttachmentMutationRequest& request,
            AttachmentMutationResult result);
        void SendSelectionResult(
            const char* selectionKey,
            bool accepted,
            bool installed,
            const std::string& status,
            const std::string& message);
    };

    PrismaBridge& GetPrismaBridge();
    // Polling thread checks physical release; game-thread tasks own input layer.
    void PollDeferredQuickMenuGameplayIsolationRelease();
}
