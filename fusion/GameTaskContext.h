#pragma once
#include <utility>
namespace k2040::fusion_qam {
    // OG F4SE drains AddTask under its task-queue critical section.
    // The executing OS thread can differ between callbacks. Mark the
    // serialized dispatch scope, rather than assuming a fixed thread ID.
    // Never enter this scope from input, rendering or player-update jobs.
    inline thread_local bool inGameTask = false;
    class GameTaskScope {
        bool previous_ = std::exchange(inGameTask, true);
    public:
        GameTaskScope() = default;
        GameTaskScope(const GameTaskScope&) = delete;
        GameTaskScope& operator=(const GameTaskScope&) = delete;
        ~GameTaskScope() { inGameTask = previous_; }
    };
    inline bool InGameTask() noexcept { return inGameTask; }
}
