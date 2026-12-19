#pragma once
#include "GuardedRefreshTransaction.h"
#include "GuardedRefreshCapabilities.h"
#include <functional>
namespace k2040::guarded_refresh {
    Outcome ExecuteNativeCandidate(AttachmentMutationRequest request,
        const std::function<bool()>& sessionCurrent,
        const std::function<bool()>& cheatMode,
        const std::function<bool()>& gameCurrent,
        const std::function<bool()>& generationCurrent);
}
