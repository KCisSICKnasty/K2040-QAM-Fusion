#include "../rd/GuardedRefreshCapabilities.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <set>
using namespace k2040::guarded_refresh;
namespace rd_runtime=k2040::rd_runtime;
enum class Status { kResolvedKnownRVA,kResolvedLocalCache,kResolvedSharedCache,
    kResolvedPattern,kResolvedLegacy,kPatternAmbiguous,kSemanticValidationFailed,
    kUnknownID,kUnresolved };
struct Result {
    std::uint64_t id;
    std::optional<std::size_t> rva;
    Status status;
};
int main() {
    unsigned cases=0;
    std::map<std::uint64_t,Capability> required;
    for(const auto& c:rd_runtime::required)
        if(c.og!=1153963) assert(c.modern && required.emplace(c.modern,c).second);
    for(const auto& c:refreshRequired) assert(required.emplace(c.modern,c).second);
    assert(required.size()==38);
    std::map<std::uint64_t,Result> results;
    std::set<std::uint64_t> checked;
    std::uint64_t invalid=0;
    auto collect=[&] {
        checked.clear();
        return CollectGuardedBindings([&](auto id){return results.at(id);},
            [&](const Capability& c,std::size_t rva){
                assert(required.contains(c.modern));
                assert(c.access==required.at(c.modern).access);
                assert(c.adjustment==required.at(c.modern).adjustment);
                assert(rva && checked.insert(c.modern).second);
                return c.modern!=invalid;
            });
    };
    for(auto source:{Status::kResolvedKnownRVA,Status::kResolvedLocalCache,
                     Status::kResolvedSharedCache,Status::kResolvedPattern}) {
        for(const auto& [id,c]:required) results.insert_or_assign(id,Result{id,id*16,source});
        auto bindings=collect();
        assert(bindings.complete() && checked.size()==38);
        assert(bindings.rva(2231392)==2231392u*16 && !bindings.rva(1153963));
        for(auto version:{std::array{1,10,980,0},std::array{1,10,984,0},
                          std::array{1,11,191,0},std::array{1,11,240,0},
                          std::array{1,11,999,0}}) {
            auto family=rd_runtime::Select(version);
            assert(Assess(family,bindings,true)==Admission::ready);
            assert(Assess(family,bindings,false)==Admission::unverifiedAbi);
            ++cases;
        }
        assert(Assess(Family::og,bindings,true)==Admission::unsupportedAbi);
        assert(Assess(Family::unsupported,bindings,true)==Admission::unsupportedAbi);
    }
    for(const auto& [id,c]:required) {
        auto saved=results.at(id);
        for(auto status:{Status::kResolvedLegacy,Status::kPatternAmbiguous,
                         Status::kSemanticValidationFailed,Status::kUnknownID,
                         Status::kUnresolved}) {
            results.at(id).status=status;
            auto b=collect();
            assert(!b.complete() && b.missing==id);
            assert(Assess(Family::ae,b,true)==Admission::missingCapability);
            assert(Assess(Family::ng,b,true)==Admission::missingCapability);
            ++cases;
        }
        results.at(id)=saved;
        results.at(id).rva=std::nullopt;
        assert(collect().missing==id);++cases;
        results.at(id).rva=0;
        assert(collect().missing==id);++cases;
        results.at(id)=saved;
        ++results.at(id).id;
        assert(collect().missing==id);++cases;
        results.at(id)=saved;
        invalid=id;
        assert(collect().missing==id);++cases;
        invalid=0;
    }
    assert(collect().complete());
    using DS=DrawEntryStatus;
    constexpr std::uintptr_t base=0x100000;
    constexpr std::size_t image=0x5000, table=0x2000, slot=table+0x648;
    const auto goodData=rd_runtime::Region{base+0x2000,base,0x1000,true,true,true,false};
    const auto goodCode=rd_runtime::Region{base+0x1000,base,0x1000,true,true,true,true};
    auto data=goodData,code=goodCode;
    std::uintptr_t target=base+0x1100;
    unsigned reads=0;
    auto verify=[&](std::size_t at,std::size_t bytes,DS expected,unsigned expectedReads) {
        reads=0;
        const auto status=ValidateDrawEntry(at,base,bytes,[&](auto address) {
            return address==base+slot?data:code;
        },[&](auto address){assert(address==base+slot);++reads;return target;});
        assert(status==expected && reads==expectedReads);
        assert(bool(DrawEntryError(status))==(status!=DS::valid));
        ++cases;
    };
    verify(table,image,DS::valid,1);
    verify(0,image,DS::outsideImage,0);
    verify(image,image,DS::outsideImage,0);
    verify(table,slot,DS::outsideImage,0);
    verify(table,slot+1,DS::unreadableSlot,0);
    verify(table,std::numeric_limits<std::size_t>::max(),DS::unreadableSlot,0);
    data.readable=false;verify(table,image,DS::unreadableSlot,0);data=goodData;
    data.executable=true;verify(table,image,DS::unreadableSlot,0);data=goodData;
    data.allocation++;verify(table,image,DS::unreadableSlot,0);data=goodData;
    data.size=slot-0x2000+1;verify(table,image,DS::unreadableSlot,0);data=goodData;
    target=0;verify(table,image,DS::invalidTarget,1);
    target=base+image;verify(table,image,DS::invalidTarget,1);
    target=base+0x1100;code.executable=false;verify(table,image,DS::invalidTarget,1);
    code=goodCode;code.image=false;verify(table,image,DS::invalidTarget,1);
    code=goodCode;verify(table,image,DS::valid,1);
    std::printf("PASS: %u function-capability cases; 38 required IDs, all RD resolution sources, no patch whitelist, missing/mismatched mappings rejected independently of version.\n",cases);
}
