#pragma once
#include <atomic>
#include <memory>
#include <utility>

namespace k2040::fusion_qam {
    namespace detail {
        // The last callback owner may be released on Fusion's worker or
        // during queue teardown. Abandonment must touch only local,
        // lifetime-safe state, never call the host, engine or logger.
        template<class Abandoned>
        struct TaskClaim {
            std::atomic_bool claimed{false};
            Abandoned abandoned;
            explicit TaskClaim(Abandoned callback):abandoned(std::move(callback)) {}
            ~TaskClaim() noexcept {
                if(!claimed.load()) {
                    try {abandoned();} catch(...) {}
                }
            }
        };
    }

    // A post can fail before or after accepting a callback. Exactly one
    // side owns the request, including synchronous and duplicate callbacks.
    // failed(started) distinguishes a rejected post from a throwing task.
    // abandoned() runs only when every owner discards an unclaimed callback.
    // A true return means submitted, not executed.
    template<class Queue,class Task,class Failed,class Abandoned>
    bool TryQueueOnce(Queue queue,Task task,Failed failed,Abandoned abandoned) {
        std::shared_ptr<detail::TaskClaim<Abandoned>> claim;
        try {
            claim=std::make_shared<detail::TaskClaim<Abandoned>>(std::move(abandoned));
            queue([claim,task=std::move(task),failed]() mutable {
                if(claim->claimed.exchange(true)) return;
                try {task();}
                catch(...) {try {failed(true);} catch(...) {}}
            });
            return true;
        } catch(...) {
            if(claim&&claim->claimed.exchange(true)) return true;
            try {failed(false);} catch(...) {}
            return false;
        }
    }

    template<class Queue,class Task,class Failed>
    bool TryQueueOnce(Queue queue,Task task,Failed failed) {
        return TryQueueOnce(std::move(queue),std::move(task),std::move(failed),[]{});
    }
}
