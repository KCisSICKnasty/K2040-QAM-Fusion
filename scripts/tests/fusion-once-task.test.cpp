#include "FusionTaskQueue.h"
#include <cassert>
#include <functional>
#include <cstdio>
#include <thread>
using namespace k2040::fusion_qam;
namespace {
    std::function<void()> posted;
    bool rejectPost=false;
}
void fusionui::QueueGameTask(std::function<void()> task) {
    posted=std::move(task);
    if(rejectPost) throw 1;
}
int main() {
    unsigned ran=0,postFailures=0,runFailures=0;
    auto task=[&]{++ran;};
    auto fail=[&](bool started){++(started?runFailures:postFailures);};
    std::function<void()> late,accepted;
    assert(!TryQueueOnce([](auto){throw 1;},task,fail));
    assert(!TryQueueOnce([&](auto fn){late=std::move(fn);throw 1;},task,fail));
    assert(ran==0&&postFailures==2&&runFailures==0);
    assert(TryQueueOnce([&](auto fn){accepted=std::move(fn);},task,fail));
    late();assert(ran==0);
    accepted();accepted();assert(ran==1);
    assert(TryQueueOnce([](auto fn){fn();throw 1;},task,fail));
    assert(ran==2&&postFailures==2);
    assert(TryQueueOnce([](auto fn){fn();fn();},[]{throw 1;},fail));
    assert(runFailures==1);
    assert(!TryQueueOnce([](auto){throw 1;},task,[](bool){throw 2;}));
    assert(TryQueueOnce([](auto fn){fn();},[]{throw 1;},[](bool){throw 2;}));
    // A close barrier that fails after the host callback has already
    // finished must not settle or fail twice.
    unsigned barriers=0;
    assert(TryQueueOnce([](auto fn){fn();throw 1;},[&]{
        assert(TryQueueOnce([](auto fn){fn();throw 1;},[&]{++barriers;},fail));
    },fail));
    assert(barriers==1&&postFailures==2&&runFailures==1);
    std::atomic_bool pending=false;
    rejectPost=true;
    unsigned ranExclusive=0,failedExclusive=0;
    const auto exclusive=[&]{assert(InGameTask());++ranExclusive;};
    const auto failure=[&]{++failedExclusive;};
    assert(!TryQueueExclusiveTask(pending,QueueTask,exclusive,failure));
    assert(!pending&&failedExclusive==1&&!InGameTask());
    auto cancelled=posted;
    rejectPost=false;
    assert(TryQueueExclusiveTask(pending,QueueTask,exclusive,failure));
    assert(pending&&!TryQueueExclusiveTask(pending,QueueTask,exclusive,failure));
    cancelled();assert(pending&&ranExclusive==0&&!InGameTask());
    posted();posted();assert(!pending&&ranExclusive==1&&!InGameTask());
    assert(TryQueueExclusiveTask(pending,QueueTask,[]{assert(InGameTask());throw 1;},failure));
    posted();assert(!pending&&failedExclusive==2&&!InGameTask());
    assert(TryQueueExclusiveTask(pending,QueueTask,exclusive,failure));
    posted();assert(!pending&&ranExclusive==2&&!InGameTask());
    // Normal submission does not establish that the callback will run.
    // Last-owner destruction must settle exactly once, including on the
    // worker thread and with copies retained by the host.
    unsigned abandoned=0;
    auto drop=[&]{assert(!InGameTask());++abandoned;};
    assert(TryQueueOnce([](auto){},task,fail,drop));
    assert(abandoned==1);
    std::function<void()> kept;
    assert(TryQueueOnce([&](auto fn){kept=std::move(fn);},task,fail,drop));
    auto another=kept;
    kept={};
    assert(abandoned==1);
    std::thread discard([copy=std::move(another)]() mutable {copy={};});
    discard.join();
    assert(abandoned==2&&ran==2&&postFailures==2&&runFailures==1);
    assert(!TryQueueOnce([&](auto fn){kept=std::move(fn);throw 1;},task,fail,drop));
    kept={};
    assert(abandoned==2&&postFailures==3);
    assert(TryQueueOnce([](auto fn){fn();},task,fail,drop));
    assert(abandoned==2&&ran==3);
    assert(TryQueueOnce([](auto fn){fn();},[]{throw 1;},fail,drop));
    assert(abandoned==2&&runFailures==2);
    assert(TryQueueOnce([](auto){},task,fail,[]{throw 3;}));
    assert(TryQueueExclusiveTask(pending,QueueTask,exclusive,failure));
    assert(pending);
    auto pendingCopy=posted;
    posted={};
    assert(pending);
    std::thread discardExclusive([copy=std::move(pendingCopy)]() mutable {copy={};});
    discardExclusive.join();
    assert(!pending&&failedExclusive==3&&ranExclusive==2);
    assert(TryQueueExclusiveTask(pending,QueueTask,exclusive,failure));
    posted();posted={};
    assert(!pending&&failedExclusive==3&&ranExclusive==3);
    std::puts("PASS: synchronous/worker callback discard, last-copy ownership and exclusive request recovery.");
    std::puts("PASS: actual exclusive queue wrapper releases pending flag and game-task scope after rejection, duplicate callback and exception.");
    std::puts("PASS: one-shot post rejection, accepted-then-thrown, late/duplicate callback, task failure and nested close barrier.");
}
