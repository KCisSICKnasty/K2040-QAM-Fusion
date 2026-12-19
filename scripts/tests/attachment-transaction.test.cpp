#include "AttachmentTransaction.h"
#include <cassert>
#include <vector>

namespace {
    using namespace k2040;
    AttachmentReturnPreparation plan;
    AttachmentMutationRequest observed;
    int preparations, returns, cancellations, applications, failReturn;
    bool cancelOK, current, cheat, invalidateAfterReturn, applyOK, game, transitionAfterReturn;
    void reset() {
        plan = {}; plan.success = true; plan.previousOmodFormId = 41;
        plan.dependentRemovalOmodFormIds = {42, 43};
        plan.looseReturns = {{71, 3, 2}, {72, 0, 1}};
        preparations = returns = cancellations = applications = 0;
        failReturn = -1; cancelOK = current = applyOK = true;
        cheat = invalidateAfterReturn = transitionAfterReturn = false; game = true; observed = {};
    }
    AttachmentMutationResult run() {
        AttachmentMutationRequest r;
        r.expectedWeaponFormId = 1; r.targetOmodFormId = 2; r.consumedAttachPointFormId = 3;
        return ExecuteAttachmentTransaction(r, [] { return current; }, [] { return cheat; }, [] { return game; });
    }
}
namespace k2040 {
    AttachmentReturnPreparation PrepareAttachmentReturn(const AttachmentMutationRequest&) { ++preparations; return plan; }
    bool ReturnLooseModThroughPickup(std::uint32_t) {
        ++returns;
        if (invalidateAfterReturn) current = false;
        if (transitionAfterReturn) { game = false; current = false; }
        return returns != failReturn;
    }
    bool CancelPreparedAttachmentReturn(const AttachmentMutationRequest& r) {
        ++cancellations; observed = r; return cancelOK;
    }
    AttachmentMutationResult ApplySimpleAttachmentChange(const AttachmentMutationRequest& r) {
        ++applications; observed = r;
        AttachmentMutationResult result; result.success = applyOK;
        result.status = applyOK ? "attachment-applied" : "engine-rejected";
        return result;
    }
    std::string ToHexFormId(std::uint32_t v) { return std::to_string(v); }
}
namespace k2040::log { void Info(std::string_view) {} }

int main() {
    reset(); assert(run().success); assert(preparations == 1 && returns == 3 && applications == 1 && cancellations == 0);
    assert(observed.expectedWeaponFormId == 1 && observed.targetOmodFormId == 2 && observed.consumedAttachPointFormId == 3);
    assert(observed.expectedPreviousOmodFormId == 41 && observed.dependentRemovalOmodFormIds == plan.dependentRemovalOmodFormIds);
    assert(observed.preparedLooseReturns.size() == 2 && observed.preparedLooseReturns[0].quantity == 2 && observed.preparedLooseReturns[1].quantity == 1);
    reset(); current = false; assert(run().status == "menu-state-changed"); assert(preparations == 0 && applications == 0);
    reset(); cheat = true; assert(run().status == "cheat-mode-changed"); assert(preparations == 0);
    reset(); plan.success = false; plan.status = "blocked"; assert(run().status == "blocked"); assert(returns == 0 && applications == 0);
    reset(); failReturn = 2; assert(run().status == "loose-mod-return-unavailable"); assert(cancellations == 1 && applications == 0); assert(observed.preparedLooseReturns[0].quantity == 1);
    reset(); failReturn = 3; cancelOK = false; assert(run().status == "prepared-return-cleanup-failed"); assert(cancellations == 1 && applications == 0); assert(observed.preparedLooseReturns[0].quantity == 2 && observed.preparedLooseReturns[1].quantity == 0);
    reset(); invalidateAfterReturn = true; assert(run().status == "menu-state-changed"); assert(cancellations == 1 && applications == 0);
    reset(); transitionAfterReturn = true; assert(run().status == "prepared-return-cleanup-failed"); assert(cancellations == 0 && applications == 0);
    reset(); applyOK = false; assert(run().status == "engine-rejected"); assert(applications == 1 && cancellations == 0); // runtime owns this rollback
    reset(); plan.looseReturns.clear(); assert(run().success); assert(returns == 0 && applications == 1);
}
