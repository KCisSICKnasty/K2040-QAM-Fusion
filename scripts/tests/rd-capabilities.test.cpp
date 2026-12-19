// Exercise the real capability policy against synthetic mappings and regions.
// No engine call, game executable, or runtime compatibility claim.
#include "../../scripts/rd/RDCapabilities.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <utility>
using namespace k2040::rd_runtime;
using Version=std::array<unsigned,4>;
constexpr Version og{1,10,163,0}, ng{1,10,984,0}, ae{1,11,240,0};
static_assert(Eligible(og));
static_assert(Select(ng)==Family::ng && Select(ae)==Family::ae);
static_assert(Select(Version{1,11,191,0})==Family::ae);
static_assert(Select(Version{1,11,137,0})==Family::ae);
static_assert(Select(Version{1,11,136,0})==Family::unsupported);
static_assert(Select(Version{1,10,980,0})==Family::ng);
static_assert(!Eligible(Version{1,10,162,0}));
static_assert(!Eligible(Version{1,10,163,1}));
static_assert(!Eligible(ng) && !Eligible(ae));
static_assert(!Eligible(Version{1,11,191,0}));
static_assert(!Eligible(Version{1,12,0,0}));
static_assert(!Eligible(Version{2,11,240,0}));
// The accepted baseline remains OG only; private owner QA is explicit.
static_assert(StartupEligible(og));
static_assert(!StartupEligible(Version{1,11,136,0}));
static_assert(!StartupEligible(Version{1,12,0,0}));
static_assert(!LayoutVerified(Family::ae));
#ifdef K2040_QAM_MODERN_OWNER_QA
static_assert(StartupEligible(ng));
static_assert(StartupEligible(Version{1,10,980,0}));
static_assert(StartupEligible(Version{1,11,137,0}));
static_assert(StartupEligible(Version{1,11,159,0}));
static_assert(StartupEligible(Version{1,11,169,0}));
static_assert(StartupEligible(Version{1,11,221,0}));
static_assert(!StartupEligible(Version{1,10,979,0}));
static_assert(!LayoutVerified(Family::ng));
static_assert(StartupEligible(ae));
static_assert(StartupEligible(Version{1,11,191,0}));
static_assert(StartupEligible(Version{1,11,999,0}));
#else
static_assert(!StartupEligible(ng));
static_assert(!StartupEligible(ae));
static_assert(!StartupEligible(Version{1,11,191,0}));
#endif

static_assert(CompleteIds(Family::og) && !CompleteIds(Family::ng) && !CompleteIds(Family::ae));
int main() {
    constexpr std::uintptr_t base=0x10000000;
    constexpr std::size_t image=0x7000000;
    std::map<std::uint64_t,std::size_t> offsets;
    std::map<std::uintptr_t,Region> regions;
    std::uintptr_t slot=0;
    auto build=[&](Family family,std::size_t displacement) {
        offsets.clear();regions.clear();slot=0;
        for(std::size_t i=0;i<required.size();++i) {
            const auto& c=required[i];
            auto id=SelectedId(family,c);
            if(!id) continue;
            const auto rva=family==Family::og?c.ogRva:0x1000*(i+1)+displacement;
            const auto address=ImageAddress(base,image,rva,c.adjustment,8);
            assert(address && offsets.emplace(id,rva).second);
            assert(regions.emplace(address,Region{address,base,16,true,true,true,c.access==Access::code}).second);
            if(c.access==Access::code && !slot) slot=address;
        }
    };
    unsigned reads=0, rejects=0;
    auto resolve=[&](std::uint64_t id)->std::optional<std::size_t>{
        assert(id);auto it=offsets.find(id);
        return it==offsets.end()?std::nullopt:std::optional{it->second};
    };
    auto region=[&](std::uintptr_t address) {
        auto it=regions.find(address);return it==regions.end()?Region{}:it->second;
    };
    auto validate=[&](const Capability& c,std::size_t rva) {
        return Mapped(c,rva,base,image,region,[&](std::uintptr_t){++reads;return slot;});
    };
    auto expect=[&](bool ok){assert(ok);++rejects;};
    build(Family::og,0);
    assert(!FirstInvalid(Family::og,resolve,validate));
    for(const auto& c:required) {
        auto rva=offsets.at(c.og);
        auto address=ImageAddress(base,image,rva,c.adjustment,8);
        const auto original=regions.at(address);
        offsets.erase(c.og);
        expect(FirstInvalid(Family::og,resolve,validate)==&c);
        offsets[c.og]=rva+1;
        expect(FirstInvalid(Family::og,resolve,validate)==&c);
        offsets[c.og]=rva;
        auto& m=regions.at(address);
        auto reject=[&]{reads=0;expect(FirstInvalid(Family::og,resolve,validate)==&c);
            if(c.access==Access::vtable) assert(reads==0);
            m=original;
        };
        m.image=false;reject();
        m.committed=false;reject();
        m.readable=false;reject();
        m.allocation=base+1;reject();
        m.executable=!original.executable;reject();
        m.size=0;reject();
        m.start=address+1;reject();
        if(c.access!=Access::code){m.size=sizeof(std::uintptr_t)-1;reject();}
        assert(!FirstInvalid(Family::og,resolve,validate));
    }
    const auto* vt=&required[18];assert(vt->access==Access::vtable);
    auto oldSlot=slot;
    slot=base+image;expect(FirstInvalid(Family::og,resolve,validate)==vt);
    slot=ImageAddress(base,image,vt->ogRva,0,8);expect(FirstInvalid(Family::og,resolve,validate)==vt);
    slot=oldSlot;assert(!FirstInvalid(Family::og,resolve,validate));
    for(const auto family:{Family::ng,Family::ae})for(auto displacement:{0x100000u,0x200000u}) {
        build(family,displacement);
        unsigned mapped=0;
        for(const auto& c:required) {
            const auto id=SelectedId(family,c);
            if(id){assert(validate(c,offsets.at(id)));++mapped;}
        }
        assert(mapped==31);
        auto* missing=FirstInvalid(family,resolve,validate);
        expect(missing && missing->og==1153963 && missing->modern==0);
    }
    expect(!ImageAddress(0,image,1,0,1));
    expect(!ImageAddress(base,image,0,0,1));
    expect(!ImageAddress(base,image,image,0,1));
    expect(!ImageAddress(base,image,image-1,0,8));
    expect(!ImageAddress(UINTPTR_MAX-4,8,1,0,1));
    expect(!ImageAddress(base,image,7,-8,8));
    expect(!ImageAddress(base,image,8,-8,8));
    expect(!ImageAddress(base,image,8,1,8));
    expect(!ImageAddress(base,image,8,PTRDIFF_MIN,8));
    expect(!Contains(Region{base,base,16,true,true,true,false},base,base+1,8,Access::data));
    std::printf("PASS: %u rejection cases; exact OG mappings, two relocated layouts per modern family, mandatory missing refresh, mapped memory and first vtable slot checks.\n",rejects);
}
