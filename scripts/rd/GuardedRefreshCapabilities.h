#pragma once
#include "RDCapabilities.h"

namespace k2040::guarded_refresh {
    using rd_runtime::Access;
    using rd_runtime::Capability;
    using rd_runtime::Family;

    // These are the additional native capabilities for the guarded
    // refresh strategy, not an executable-version allowlist.
    inline constexpr std::array<Capability,7> refreshRequired{{
        {0,4798287,0,Access::data,0}, // ActorEquipManager singleton
        {0,2231392,0,Access::code,0}, // EquipObject
        {0,2231395,0,Access::code,0}, // UnequipObject
        {0,2229952,0,Access::code,0}, // Actor::SetCurrentAmmoCount
        {0,1527616,0,Access::vtable,0}, // EquippedWeaponData
        {0,872967,0,Access::vtable,0}, // TESObjectWEAP::InstanceData
        {0,1400465,0,Access::vtable,0}, // PlayerCharacter
    }};
    constexpr bool IsGuardedFamily(Family family) {
        return family==Family::ng || family==Family::ae;
    }

    // RD's known, cached and pattern resolution paths all require the
    // same independent mapped-image validation. A legacy table result
    // alone does not establish a modern canonical ID.
    template<class Status>
    constexpr bool RuntimeResolved(Status status) {
        return status==Status::kResolvedKnownRVA ||
            status==Status::kResolvedLocalCache ||
            status==Status::kResolvedSharedCache ||
            status==Status::kResolvedPattern;
    }

    // Build the contract once, and reject accidental duplicate or omitted
    // IDs at compile time instead of searching previously bound IDs at runtime.
    inline constexpr auto guardedRequired=[] {
        std::array<Capability,rd_runtime::required.size()-1+refreshRequired.size()> result{};
        std::size_t n=0;
        for(const auto& c:rd_runtime::required)
            if(c.og!=1153963) result.at(n++)=c;
        for(const auto& c:refreshRequired) result.at(n++)=c;
        return result;
    }();
    static_assert([] {
        for(std::size_t i=0;i<guardedRequired.size();++i) {
            if(!guardedRequired[i].modern) return false;
            for(std::size_t j=0;j<i;++j)
                if(guardedRequired[i].modern==guardedRequired[j].modern) return false;
        }
        return true;
    }(),"Guarded refresh requires unique, nonzero canonical IDs");

    struct Binding { std::uint64_t id{}; std::size_t rva{}; };
    struct Bindings {
        std::array<Binding,guardedRequired.size()> entries{};
        std::size_t count{};
        std::uint64_t missing{};
        bool complete() const { return count==entries.size() && !missing; }
        std::size_t rva(std::uint64_t id) const {
            for(std::size_t i=0;i<count;++i)
                if(entries[i].id==id) return entries[i].rva;
            return 0;
        }
    };
    template<class Resolve,class Validate>
    Bindings CollectGuardedBindings(Resolve resolve,Validate validate) {
        Bindings out;
        for(const auto& c:guardedRequired) {
            const auto mapped=resolve(c.modern);
            if(mapped.id!=c.modern || !mapped.rva || !*mapped.rva ||
                !RuntimeResolved(mapped.status) || !validate(c,*mapped.rva)) {
                out.missing=c.modern;
                return out;
            }
            out.entries[out.count++]={c.modern,*mapped.rva};
        }
        return out;
    }

    enum class DrawEntryStatus { valid, outsideImage, unreadableSlot, invalidTarget };
    constexpr const char* DrawEntryError(DrawEntryStatus status) {
        switch(status) {
        case DrawEntryStatus::valid:return nullptr;
        case DrawEntryStatus::outsideImage:return "Draw virtual slot outside image";
        case DrawEntryStatus::unreadableSlot:return "Draw virtual slot unreadable";
        case DrawEntryStatus::invalidTarget:return "Draw virtual target rejected";
        }
        return "Draw virtual target rejected";
    }
    template<class RegionAt,class ReadSlot>
    DrawEntryStatus ValidateDrawEntry(std::size_t table,std::uintptr_t base,
            std::size_t image,RegionAt regionAt,ReadSlot readSlot) {
        // Independently corroborated compiler slot 201 (0x648).
        constexpr std::size_t offset=0x648;
        if(!table || table>=image || offset>=image-table)
            return DrawEntryStatus::outsideImage;
        const auto slot=rd_runtime::ImageAddress(base,image,table+offset,0,sizeof(std::uintptr_t));
        if(!slot || !rd_runtime::Contains(regionAt(slot),base,slot,sizeof(std::uintptr_t),Access::data))
            return DrawEntryStatus::unreadableSlot;
        const auto target=readSlot(slot);
        if(target<=base || target-base>=image ||
           !rd_runtime::Contains(regionAt(target),base,target,1,Access::code))
            return DrawEntryStatus::invalidTarget;
        return DrawEntryStatus::valid;
    }

    enum class Admission { unsupportedAbi, missingCapability, unverifiedAbi, ready };
    inline Admission Assess(Family family,const Bindings& bindings,bool layoutVerified) {
        if(!IsGuardedFamily(family)) return Admission::unsupportedAbi;
        if(!bindings.complete()) return Admission::missingCapability;
        // Address presence or a successful pattern is not proof of the
        // layouts, calling contracts and equipment semantics we use.
        return layoutVerified?Admission::ready:Admission::unverifiedAbi;
    }
}
