#pragma once
#include "GameTaskContext.h"
#include "OnceTask.h"
#include <fusionui/Tasks.h>
#include <functional>
#include <atomic>
#include <utility>
namespace k2040::fusion_qam {
    // Fusion posts through its elected host worker to F4SE AddTask.
    // Preserve that route, which avoids the render/task lock cycle.
    inline void QueueTask(std::function<void()> task) {
        fusionui::QueueGameTask([task = std::move(task)] {
            GameTaskScope scope;
            task();
        });
    }
    // A settings request owns the pending flag until its one callback
    // settles. A failed post or throwing callback cannot strand the UI,
    // execute a cancelled request, or release a later request's flag.
    template<class Queue,class Task,class Failed>
    bool TryQueueExclusiveTask(std::atomic_bool& pending,Queue queue,Task task,Failed failed) {
        if(pending.exchange(true)) return false;
        // The caller's failure callback must be local-state-only, since
        // the host may destroy the last pending callback on its worker.
        auto release=[&pending,failed=std::move(failed)]() mutable {
            try {failed();} catch(...) {}
            pending.store(false);
        };
        return TryQueueOnce(std::move(queue),[&pending,task=std::move(task)]() mutable {
            task();
            pending.store(false);
        },[release](bool) mutable {release();},release);
    }
}
