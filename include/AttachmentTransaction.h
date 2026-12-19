#pragma once

#include "RuntimeState.h"
#include "Logger.h"

#include <utility>

namespace k2040
{
    // Renderer-independent, synchronous game-thread transaction. The caller
    // owns the menu session and must never queue the individual stages.
    // The existing runtime performs live stack, dependency and inventory
    // revalidation and owns rollback after ApplySimpleAttachmentChange.
    template <class SessionCurrent, class CheatMode, class GameCurrent>
    AttachmentMutationResult ExecuteAttachmentTransaction(
        AttachmentMutationRequest request, SessionCurrent&& sessionCurrent,
        CheatMode&& currentCheatMode, GameCurrent&& gameCurrent)
    {
        const auto failure = [](std::string status, std::string message) {
            AttachmentMutationResult result;
            result.status = std::move(status);
            result.message = std::move(message);
            return result;
        };
        if (!sessionCurrent()) {
            return failure("menu-state-changed", "The weapon menu changed before the attachment could be applied.");
        }
        if (currentCheatMode() != request.cheatMode) {
            return failure("cheat-mode-changed", "Cheat mode changed before the attachment could be applied.");
        }
        const auto preparation = PrepareAttachmentReturn(request);
        if (!preparation.success) {
            return failure(preparation.status, preparation.message);
        }
        request.expectedPreviousOmodFormId = preparation.previousOmodFormId;
        request.unsafeOverrideUsed = preparation.unsafeOverrideUsed;
        request.dependentRemovalOmodFormIds = preparation.dependentRemovalOmodFormIds;
        for (const auto& planned : preparation.looseReturns) {
            auto prepared = planned;
            prepared.quantity = 0;
            request.preparedLooseReturns.push_back(prepared);
            auto& progress = request.preparedLooseReturns.back();
            for (std::uint32_t item = 0; item < planned.quantity; ++item) {
                log::Info("Returning an installed loose mod through Fallout's pickup path: form=" +
                    ToHexFormId(planned.looseFormId) + ", count=" +
                    std::to_string(planned.countBefore + item) + "->" +
                    std::to_string(planned.countBefore + item + 1) + ".");
                if (!ReturnLooseModThroughPickup(planned.looseFormId)) {
                    const bool cancelled = gameCurrent() && CancelPreparedAttachmentReturn(request);
                    return failure(cancelled ? "loose-mod-return-unavailable" : "prepared-return-cleanup-failed",
                        cancelled ? "Fallout's inventory return path was unavailable, so no weapon change was made."
                                  : "The inventory return failed and could not be undone. Reload the test save before continuing.");
                }
                ++progress.quantity;
                if (!sessionCurrent() || currentCheatMode() != request.cheatMode) {
                    const bool cancelled = gameCurrent() && CancelPreparedAttachmentReturn(request);
                    return failure(cancelled ? "menu-state-changed" : "prepared-return-cleanup-failed",
                        cancelled ? "The weapon menu changed before the attachment could be applied."
                                  : "Inventory restoration could not be verified. Reload the test save before continuing.");
                }
            }
        }
        if (!sessionCurrent() || currentCheatMode() != request.cheatMode) {
            const bool cancelled = gameCurrent() && CancelPreparedAttachmentReturn(request);
            return failure(cancelled ? "menu-state-changed" : "prepared-return-cleanup-failed",
                cancelled ? "The weapon menu changed before the attachment could be applied."
                          : "The weapon menu changed and the prepared inventory return could not be undone. Reload the test save before continuing.");
        }
        return ApplySimpleAttachmentChange(request);
    }
}
