#include "GuardedRefreshTransaction.h"
#include "FusionLifecycle.h"
#include <cassert>
#include <cstdio>
#include <functional>
#include <string>
using namespace k2040;
using namespace k2040::guarded_refresh;
using fusion_qam::Lifecycle;

namespace {
    State baseline() {
        return {{1,2,3,4,5,6,0,0},{100,101},1,200,7,12,100,1,7,Equipment::target,Draw::drawn,false,0,8};
    }
    struct Backend {
        State state=baseline(), committed;
        bool active=true, failBefore=false, failAfter=false;
        unsigned reads=0;
        std::string calls;
        std::function<void(Backend&)> onEquip, onRead;
        bool current() const {return active;}
        std::optional<State> capture() {return failBefore?std::nullopt:std::optional{state};}
        std::optional<State> captureCommitted(const EquippedWeaponInfo&) {
            committed=state;return failAfter?std::nullopt:std::optional{state};
        }
        std::optional<State> observe() {++reads;if(onRead)onRead(*this);return active?std::optional{state}:std::nullopt;}
        void unequip() {calls+='U';state.equipment=Equipment::empty;state.slotMask=0;state.equipSlot=0;state.loaded=0;state.draw=Draw::holstered;}
        void equip() {calls+='E';state=committed;if(onEquip)onEquip(*this);}
        void setLoaded(std::uint32_t count) {calls+='A';state.loaded=count;}
        void setDraw(Draw draw) {calls+='D';state.draw=draw;}
    };
    Backend b;
    Lifecycle life;
    unsigned prepares,returns,applies,cancels;
    std::uint64_t game,session,revision;
    bool cheat,applyOK,cleanupOK,throwApply,throwPrepare,gameAvailable;
    std::function<void()> duringReturn,duringApply;
    void reset() {
        b={};life={};assert(life.allowGame(0));assert(life.reserveOpen());
        assert(life.begin(0,life.revision));life.focus(true);
        game=life.game;session=life.session;revision=life.revision;
        assert(life.select(game,session,revision));
        prepares=returns=applies=cancels=0;cheat=false;applyOK=cleanupOK=gameAvailable=true;
        throwApply=throwPrepare=false;duringReturn={};duringApply={};
    }
    Outcome run() {
        AttachmentMutationRequest request;request.expectedWeaponFormId=4;request.targetOmodFormId=102;
        return Execute(b,request,[&]{return life.current(game,session,revision);},
            [&]{return cheat;},[&]{return gameAvailable && life.eligible && life.game==game;},
            [&]{return life.game==game;});
    }
}
namespace k2040 {
    AttachmentReturnPreparation PrepareAttachmentReturn(const AttachmentMutationRequest&) {
        ++prepares;if(throwPrepare)throw 1;
        AttachmentReturnPreparation p;p.success=true;p.looseReturns={{71,0,1}};
        return p;
    }
    bool ReturnLooseModThroughPickup(std::uint32_t) {
        ++returns;if(duringReturn)duringReturn();return true;
    }
    bool CancelPreparedAttachmentReturn(const AttachmentMutationRequest&) {++cancels;return cleanupOK;}
    AttachmentMutationResult ApplySimpleAttachmentChange(const AttachmentMutationRequest&) {
        ++applies;if(throwApply)throw 1;
        if(applyOK)b.state.attachments={100,102};
        if(duringApply)duringApply();
        AttachmentMutationResult result;result.success=applyOK;result.status=applyOK?"attachment-applied":"engine-rejected";
        return result;
    }
    std::string ToHexFormId(std::uint32_t v) {return std::to_string(v);}
}
namespace k2040::log {void Info(std::string_view) {}}
int main() {
    unsigned cases=0;
    auto expect=[&](Phase phase,bool success,unsigned prep,unsigned ret,unsigned apply,unsigned cancel,
                    const char* calls,bool latch) {
        auto result=run();
        assert(result.phase==phase && result.transaction.success==success);
        assert(prepares==prep && returns==ret && applies==apply && cancels==cancel && b.calls==calls);
        assert(LatchForGame(life,game,result.needsUnsafeLatch())==latch);
        if(latch){assert(life.unsafe);life.focus(false);assert(!life.reserveOpen());}
        ++cases;
    };
    reset();expect(Phase::refreshed,true,1,1,1,0,"UE",false);
    assert(b.state.attachments==std::vector<std::uint64_t>({100,102}));
    reset();b.failBefore=true;expect(Phase::refused,false,0,0,0,0,"",false);
    reset();b.state.locked=true;expect(Phase::refused,false,0,0,0,0,"",false);
    reset();b.state.count=2;expect(Phase::refused,false,0,0,0,0,"",false);
    reset();life.focus(false);expect(Phase::refused,false,0,0,0,0,"",false);
    reset();cheat=true;expect(Phase::refused,false,0,0,0,0,"",false);
    reset();duringReturn=[] {++b.state.identity.stack;};expect(Phase::transactionFailed,false,1,1,0,1,"",false);
    reset();duringReturn=[] {++b.state.identity.extra;};cleanupOK=false;expect(Phase::transactionFailed,false,1,1,0,1,"",true);
    reset();duringReturn=[] {life.focus(false);};expect(Phase::transactionFailed,false,1,1,0,1,"",false);
    reset();duringReturn=[] {life.invalidateGame();};expect(Phase::transactionFailed,false,1,1,0,0,"",false);
    reset();applyOK=false;expect(Phase::transactionFailed,false,1,1,1,0,"",false);
    reset();throwPrepare=true;expect(Phase::unsafe,false,1,0,0,0,"",true);
    reset();throwApply=true;expect(Phase::unsafe,false,1,1,1,0,"",true);
    reset();duringApply=[] {life.invalidateGame();assert(life.allowGame(life.game));};
    expect(Phase::obsolete,true,1,1,1,0,"",false);
    reset();duringApply=[] {life.focus(false);};expect(Phase::refreshed,true,1,1,1,0,"UE",false);
    reset();duringApply=[] {++b.state.identity.stack;};expect(Phase::unsafe,true,1,1,1,0,"",true);
    reset();b.failAfter=true;expect(Phase::unsafe,true,1,1,1,0,"",true);
    reset();duringApply=[] {++b.state.capacity;};expect(Phase::committedUnrefreshed,true,1,1,1,0,"",false);
    reset();duringApply=[] {++b.state.ammo;};expect(Phase::committedUnrefreshed,true,1,1,1,0,"",false);
    reset();duringApply=[] {b.state.draw=Draw::holstered;};expect(Phase::committedUnrefreshed,true,1,1,1,0,"",false);
    reset();duringApply=[] {b.state.loaded=5;};b.onEquip=[](auto& b){b.state.loaded=12;};
    expect(Phase::refreshed,true,1,1,1,0,"UEA",false);assert(b.state.loaded==5);
    reset();b.onEquip=[](auto& b){++b.state.identity.extra;};expect(Phase::unsafe,true,1,1,1,0,"UE",true);
    reset();b.onEquip=[](auto& b){++b.state.inventoryAmmo;life.focus(false);};expect(Phase::unsafe,true,1,1,1,0,"UE",true);
    reset();b.onEquip=[](auto&){life.invalidateGame();assert(life.allowGame(life.game));};
    expect(Phase::obsolete,true,1,1,1,0,"UE",false);
    reset();duringApply=[] {b.onRead=[](auto& b){++b.state.identity.extra;};};
    expect(Phase::unsafe,true,1,1,1,0,"",true);
    reset();duringReturn=[] {++b.state.instanceData;};
    expect(Phase::transactionFailed,false,1,1,0,1,"",false);
    reset();duringApply=[] {++b.state.instanceData;};
    expect(Phase::refreshed,true,1,1,1,0,"UE",false);
    reset();b.onEquip=[](auto& b){++b.state.instanceData;};
    expect(Phase::unsafe,true,1,1,1,0,"UE",true);
    reset();gameAvailable=false;expect(Phase::refused,false,0,0,0,0,"",false);
    reset();duringApply=[] {gameAvailable=false;};
    expect(Phase::unsafe,true,1,1,1,0,"",true);
    reset();b.onEquip=[](auto& b){gameAvailable=false;b.active=false;};
    expect(Phase::unsafe,true,1,1,1,0,"UE",true);
    reset();duringReturn=[] {gameAvailable=false;};
    expect(Phase::transactionFailed,false,1,1,0,0,"",true);
    std::printf("PASS: %u original-transaction integration cases, same-stack preflight, committed-state recovery and save-generation latch.\n",cases);
}
