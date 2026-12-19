#include "../../scripts/rd/GuardedRefreshPolicy.h"
#include <cassert>
#include <cstdio>
#include <functional>
#include <random>
#include <string>
#include <utility>
using namespace k2040::guarded_refresh;
static State Baseline() {
    return {{1,2,3,4,5,6,0,0},{100,101},1,200,7,12,100,1,7,Equipment::target,Draw::drawn,false,0,8};
}
struct Backend {
    State state=Baseline();
    State original=state;
    bool active=true, returnStale=false;
    unsigned reads=0;
    std::string calls;
    std::function<void(Backend&)> onUnequip,onEquip,onAmmo,onDraw;
    std::function<void(Backend&)> onRead;
    bool current() const {return active;}
    std::optional<State> observe() {
        ++reads;
        if(onRead) onRead(*this);
        if(!active && !returnStale)return std::nullopt;
        return state;
    }
    void unequip() {
        calls+='U';state.equipment=Equipment::empty;state.slotMask=0;state.equipSlot=0;
        state.loaded=0;state.draw=Draw::holstered;
        if(onUnequip)onUnequip(*this);
    }
    void equip() {
        calls+='E';state=original;
        if(onEquip)onEquip(*this);
    }
    void setLoaded(std::uint32_t n) {
        calls+='A';state.loaded=n;if(onAmmo)onAmmo(*this);
    }
    void setDraw(Draw draw) {
        calls+='D';state.draw=draw;if(onDraw)onDraw(*this);
    }
};
int main() {
    unsigned cases=0;
    auto check=[&](Backend b,State expected,Result result,const char* calls) {
        assert(Run(b,expected)==result);
        assert(b.calls==calls);
        if(result==Result::restored)assert(b.state==expected);
        ++cases;
    };
    const auto expected=Baseline();
    check({},expected,Result::restored,"UE");
    {Backend b;b.original.draw=b.state.draw=Draw::holstered;check(b,b.state,Result::restored,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.loaded=12;b.state.draw=Draw::holstered;};check(b,expected,Result::restored,"UEAD");}
    {Backend b;b.onEquip=[](auto& b){b.state.loaded=0;};check(b,expected,Result::restored,"UEA");}
    {Backend b;b.onEquip=[](auto& b){b.state.draw=Draw::holstered;};check(b,expected,Result::restored,"UED");}
    {Backend b;b.onUnequip=[](auto& b){b.state=b.original;};check(b,expected,Result::unchanged,"U");}
    {Backend b;b.active=false;check(b,expected,Result::rejected,"");}
    for(auto invalid : {std::function<void(State&)>([](auto& s){s.locked=true;}),
        std::function<void(State&)>([](auto& s){s.count=2;}),
        std::function<void(State&)>([](auto& s){s.identity.extra=0;}),
        std::function<void(State&)>([](auto& s){s.instanceData=0;}),
        std::function<void(State&)>([](auto& s){s.identity.equipIndex=2;}),
        std::function<void(State&)>([](auto& s){s.ammo=0;}),
        std::function<void(State&)>([](auto& s){s.capacity=0;}),
        std::function<void(State&)>([](auto& s){s.loaded=13;}),
        std::function<void(State&)>([](auto& s){s.draw=Draw::transitioning;}),
        std::function<void(State&)>([](auto& s){s.equipment=Equipment::other;}),
        std::function<void(State&)>([](auto& s){s.equipSlot=0;})}) {
        Backend b;invalid(b.state);check(b,b.state,Result::rejected,"");
    }
    for(auto changed:{std::function<void(State&)>([](auto& s){++s.identity.stack;}),
        std::function<void(State&)>([](auto& s){++s.identity.extra;}),
        std::function<void(State&)>([](auto& s){++s.instanceData;}),
        std::function<void(State&)>([](auto& s){++s.identity.process;}),
        std::function<void(State&)>([](auto& s){++s.identity.player;}),
        std::function<void(State&)>([](auto& s){++s.identity.inventory;}),
        std::function<void(State&)>([](auto& s){++s.identity.stackIndex;}),
        std::function<void(State&)>([](auto& s){s.attachments.push_back(102);}),
        std::function<void(State&)>([](auto& s){s.attachments[0]^=1ull<<40;}),
        std::function<void(State&)>([](auto& s){s.attachmentTemplate++;}),
        std::function<void(State&)>([](auto& s){s.count=2;}),
        std::function<void(State&)>([](auto& s){s.locked=true;})}) {
        {Backend b;changed(b.state);check(b,expected,Result::rejected,"");}
        {Backend b;b.onUnequip=[=](auto& b){changed(b.state);};check(b,expected,Result::unsafe,"U");}
        {Backend b;b.onEquip=[=](auto& b){changed(b.state);};check(b,expected,Result::unsafe,"UE");}
    }
    {Backend b;b.onUnequip=[](auto& b){b.active=false;};check(b,expected,Result::unsafe,"U");}
    {Backend b;b.onUnequip=[](auto& b){b.state.equipment=Equipment::other;};check(b,expected,Result::unsafe,"U");}
    {Backend b;b.onUnequip=[](auto& b){b.state.slotMask=1;};check(b,expected,Result::unsafe,"U");}
    {Backend b;b.onEquip=[](auto& b){b.active=false;};check(b,expected,Result::unsafe,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.equipment=Equipment::empty;};check(b,expected,Result::unsafe,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.ammo++;};check(b,expected,Result::unsafe,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.capacity--;};check(b,expected,Result::unsafe,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.inventoryAmmo--;b.state.loaded++;};check(b,expected,Result::unsafe,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.equipSlot++;};check(b,expected,Result::unsafe,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.slotMask=2;};check(b,expected,Result::unsafe,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.draw=Draw::transitioning;};check(b,expected,Result::unsafe,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.loaded=13;};check(b,expected,Result::unsafe,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.loaded=12;};b.onAmmo=[](auto& b){b.state.loaded=12;};check(b,expected,Result::unsafe,"UEA");}
    {Backend b;b.onEquip=[](auto& b){b.state.loaded=12;};b.onAmmo=[](auto& b){b.state.inventoryAmmo--;};check(b,expected,Result::unsafe,"UEA");}
    {Backend b;b.onEquip=[](auto& b){b.state.loaded=12;};b.onAmmo=[](auto& b){b.active=false;};check(b,expected,Result::unsafe,"UEA");}
    {Backend b;b.onEquip=[](auto& b){b.state.draw=Draw::holstered;};b.onDraw=[](auto& b){b.state.draw=Draw::transitioning;};check(b,expected,Result::unsafe,"UED");}
    {Backend b;b.onEquip=[](auto& b){b.state.draw=Draw::holstered;};b.onDraw=[](auto& b){b.state.loaded++;};check(b,expected,Result::unsafe,"UED");}
    {Backend b;b.onEquip=[](auto& b){b.state.draw=Draw::holstered;};b.onDraw=[](auto& b){b.active=false;};check(b,expected,Result::unsafe,"UED");}
    {Backend b;b.onRead=[](auto& b){if(b.reads==2)b.active=false;};check(b,expected,Result::unsafe,"U");}
    {Backend b;b.onRead=[](auto&){throw 1;};check(b,expected,Result::rejected,"");}
    {Backend b;b.onUnequip=[](auto&){throw 1;};check(b,expected,Result::unsafe,"U");}
    {Backend b;b.onEquip=[](auto&){throw 1;};check(b,expected,Result::unsafe,"UE");}
    {Backend b;b.onEquip=[](auto& b){b.state.loaded=0;};b.onAmmo=[](auto&){throw 1;};check(b,expected,Result::unsafe,"UEA");}
    {Backend b;b.onEquip=[](auto& b){b.state.draw=Draw::holstered;};b.onDraw=[](auto&){throw 1;};check(b,expected,Result::unsafe,"UED");}
    // A provider returning a stale state after invalidation must never
    // report unchanged/restored or make another equipment call.
    for(unsigned read:{1u,2u,3u,4u}) {
        Backend b;b.returnStale=true;
        b.onRead=[=](auto& b){if(b.reads==read)b.active=false;};
        if(read==4)b.onEquip=[](auto& b){b.state.loaded=0;};
        check(b,expected,read==1?Result::rejected:Result::unsafe,
            read==1?"":read==2?"U":read==3?"UE":"UEA");
    }
    // Compare the single-sort implementation with the old two-sort
    // projection on repeatable input, including duplicate IDs and ranks.
    std::mt19937 rng(2040);
    for(unsigned n=0;n<1000;++n) {
        std::vector<std::uint64_t> records;
        std::vector<std::uint32_t> ids;
        for(unsigned i=0;i<n%49;++i) {
            const auto id=std::uint32_t(rng()%13+1);
            records.push_back(std::uint64_t{id} | (std::uint64_t{rng()%8}<<32) |
                (std::uint64_t{rng()%16}<<40));
            ids.push_back(id);
        }
        std::sort(ids.begin(),ids.end());
        auto prior=records,shuffled=records;
        std::sort(prior.begin(),prior.end());
        std::shuffle(shuffled.begin(),shuffled.end(),rng);
        assert(CanonicalAttachments(records,ids) && CanonicalAttachments(shuffled,ids));
        assert(records==shuffled);
        std::sort(shuffled.begin(),shuffled.end());
        assert(prior==shuffled);
        if(!ids.empty()) {
            auto mismatch=ids;mismatch.back()+=100;
            assert(!CanonicalAttachments(records,mismatch));
            mismatch=ids;mismatch.pop_back();
            assert(!CanonicalAttachments(records,mismatch));
            records[0]^=1ull<<40;
            assert(CanonicalAttachments(records,ids));
            std::sort(records.begin(),records.end());
            assert(records!=prior);
        }
    }
    std::puts("PASS: 1000 canonical attachment cases, old/new ID and full-record parity.");
    std::printf("PASS: %u guarded refresh scenarios, exact identity, ammo, locks, draw state and bounded recovery.\n",cases);
}
