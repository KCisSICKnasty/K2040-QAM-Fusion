#pragma once
#include "GuardedRefreshPolicy.h"
#include "AttachmentTransaction.h"

namespace k2040::guarded_refresh {
    enum class Phase { refused, transactionFailed, obsolete, refreshed, committedUnrefreshed, unsafe };
    struct Outcome {
        AttachmentMutationResult transaction;
        Phase phase{Phase::refused};
        bool needsUnsafeLatch() const {
            return phase==Phase::unsafe || transaction.status=="rollback-failed" ||
                transaction.status=="prepared-return-cleanup-failed";
        }
    };
    inline Outcome Refused() {
        Outcome out;
        out.transaction.status="refresh-preflight-rejected";
        out.transaction.message="This weapon cannot be refreshed safely. No attachment change was made.";
        return out;
    }
    // OMOD contents may legitimately change during the original transaction.
    // The equipment identity, slot and lock state must not. Ammo/capacity
    // changes are separately reported as committed but unrefreshed.
    inline bool SameTarget(const State& before,const State& after) {
        return Ready(before) && Ready(after) && before.identity==after.identity &&
            before.equipSlot==after.equipSlot && before.slotMask==after.slotMask;
    }
    template<class Backend,class Session,class Cheat,class Game,class Generation>
    Outcome Execute(Backend& backend,AttachmentMutationRequest request,
                    Session sessionCurrent,Cheat cheatMode,Game gameCurrent,
                    Generation generationCurrent) {
        Outcome out;
        std::optional<State> before;
        try {
            if(!gameCurrent() || !sessionCurrent() || cheatMode()!=request.cheatMode) return Refused();
            before=backend.capture();
            if(!before || !Ready(*before) || !backend.current() || !gameCurrent() || !sessionCurrent()) return Refused();
        } catch(...) {return Refused();}
        // Exactly the original transaction, including prepared returns and rollback.
        // On unexpected exceptions we cannot establish whether a write happened.
        try {
            const auto stillExact=[&] {
                try {
                    if(!gameCurrent() || !sessionCurrent()) return false;
                    const auto observed=ObserveCurrent(backend);
                    return observed && *observed==*before && gameCurrent() && sessionCurrent();
                } catch(...) {return false;}
            };
            out.transaction=ExecuteAttachmentTransaction(std::move(request),stillExact,cheatMode,gameCurrent);
        } catch(...) {
            out.transaction.status="attachment-state-unverified";
            out.transaction.message="Attachment state could not be verified. Reload before continuing.";
            out.phase=Phase::unsafe;
            return out;
        }
        if(!out.transaction.success) {out.phase=Phase::transactionFailed;return out;}
        // Temporary loss of game readiness is not proof of a new save.
        // An unverified committed change must latch in the same generation.
        const auto unavailable=[&] {
            return generationCurrent()?Phase::unsafe:Phase::obsolete;
        };
        try {
            if(!gameCurrent()) {out.phase=unavailable();return out;}
            const auto after=backend.captureCommitted(out.transaction.weaponInfo);
            if(!gameCurrent()) {out.phase=unavailable();return out;}
            if(!after || !backend.current() || !SameTarget(*before,*after)) {
                out.phase=Phase::unsafe;
            } else if(before->ammo!=after->ammo || before->capacity!=after->capacity ||
                      before->draw!=after->draw) {
                // A successfully committed attachment may change ammo or
                // capacity. Never restore pre-mutation values or replay it.
                out.phase=Phase::committedUnrefreshed;
            } else {
                const auto result=Run(backend,*after);
                if(!gameCurrent()) out.phase=unavailable();
                else if(result==Result::restored) out.phase=Phase::refreshed;
                else if(result==Result::unsafe) out.phase=Phase::unsafe;
                else {
                    const auto observed=ObserveCurrent(backend);
                    if(!gameCurrent()) out.phase=unavailable();
                    else out.phase=observed && *observed==*after?
                        Phase::committedUnrefreshed:Phase::unsafe;
                }
            }
        } catch(...) {out.phase=Phase::unsafe;}
        return out;
    }
    // Must run under the same lifecycle mutex as the other QAM unsafe
    // outcomes. A closed menu still latches, a replaced game never does.
    template<class Lifecycle>
    bool LatchForGame(Lifecycle& life,std::uint64_t game,bool unsafe) {
        if(life.game!=game || !unsafe) return false;
        life.latchUnsafe();
        return true;
    }
}
