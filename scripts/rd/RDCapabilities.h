#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

// Shared QAM runtime capability contract. Modern IDs are the exact
// canonical IDs selected by the pinned RD SDK (including its NG bridge).
// A known address is not proof of ABI compatibility. Zero means unavailable.
namespace k2040::rd_runtime {
    enum class Family { unsupported, og, ng, ae };
    template<class Version>
    constexpr Family Select(const Version& v) {
        if(v[0]!=1) return Family::unsupported;
        if(v[1]==10 && v[2]==163 && v[3]==0) return Family::og;
        if(v[1]==10 && v[2]>=980) return Family::ng;
        if(v[1]==11 && v[2]>=137) return Family::ae;
        return Family::unsupported;
    }
    enum class Access { code, data, vtable };
    struct Capability {
        std::uint64_t og, modern;
        std::size_t ogRva;
        Access access;
        std::ptrdiff_t adjustment;
    };
    inline constexpr std::array<Capability,32> required{{
        { 226372, 2661402, 0x36D7890, Access::data, -8 }, // TESFullName::SparseFullNameMap
        { 303410, 2698073, 0x5AA4388, Access::data, 0 }, // PlayerCharacter::Singleton
        { 325206, 4799307, 0x59DA210, Access::data, 0 }, // ControlMap::Singleton
        { 343176, 4471522, 0x48A0, Access::code, 0 }, // MemoryManager::Singleton
        { 422985, 4796465, 0x58D36C8, Access::data, 0 }, // TESForm::AllForms
        { 500304, 2192301, 0x1140B0, Access::code, 0 }, // TESDataHandler::CreateReferenceAtLocation
        { 507142, 2268729, 0x1B43DB0, Access::code, 0 }, // BSStringPool::GetEntry_char
        { 520890, 4796375, 0x58D0AD8, Access::data, 0 }, // MenuControls::Singleton
        { 548587, 4796314, 0x58D0898, Access::data, 0 }, // UI::Singleton
        { 578487, 2707105, 0x65774B8, Access::data, 0 }, // UI::GetMenuMapRWLock
        { 652767, 2267872, 0x1B0EFD0, Access::code, 0 }, // MemoryManager::Allocate
        { 659507, 2189206, 0x4E6A0, Access::code, 0 }, // BGSMod::Container::GetData
        { 691815, 4796476, 0x58D4130, Access::data, 0 }, // TESForm::AllFormsMapLock
        { 711558, 4796135, 0x58CF080, Access::data, 0 }, // TESDataHandler::Singleton
        { 753531, 2201147, 0x40C750, Access::code, 0 }, // TESObjectREFR::ActivateRef
        { 756304, 2698043, 0x5AA4278, Access::data, 0 }, // Main::Singleton
        { 894081, 2194163, 0x1ABB40, Access::code, 0 }, // BGSInventoryList::GetItemCount
        { 967277, 2188681, 0xAC90, Access::code, 0 }, // BSPointerHandle::BSPointerHandleManagerInterface::GetSmartPointer
        { 1045422, 1045422, 0x2D11060, Access::vtable, 0 }, // BGSInventoryItem__ModifyModDataFunctor
        { 1095748, 2197563, 0x2F7B50, Access::code, 0 }, // BGSObjectInstance::ctor
        { 1095775, 4799330, 0x59DA3C0, Access::data, 0 }, // BGSKeyword::TypedKeywords
        { 1153963, 0, 0x1403730, Access::code, 0 }, // QAM explicit OG refresh
        { 1204430, 2268720, 0x1B42FD0, Access::code, 0 }, // BSStringPool::Entry::Release
        { 1309967, 1309967, 0x36D67D0, Access::data, 0 }, // TESForm::GetFormEnumString
        { 1318331, 2231089, 0xDFF9A0, Access::code, 0 }, // Actor::GetEquippedItem
        { 1354005, 2194179, 0x1AC7F0, Access::code, 0 }, // BGSInventoryList::FindAndWriteStackDataForItem
        { 1359613, 2197514, 0x2F1DD0, Access::code, 0 }, // BGSMod::Attachment::Mod::GetLooseMod
        { 1376557, 2193103, 0x153690, Access::code, 0 }, // TESForm::GetFile
        { 1396707, 2201150, 0x40DA90, Access::code, 0 }, // TESObjectREFR::Enable
        { 1425657, 2192245, 0x244D0, Access::code, 0 }, // BSSpinLock::lock
        { 1573164, 2267897, 0x1B10930, Access::code, 0 }, // BSSpinLock::BSReadWriteLock::lock_read
        { 1582181, 2267874, 0x1B0F2E0, Access::code, 0 }, // MemoryManager::Deallocate
    }};
    constexpr std::uint64_t SelectedId(Family family,const Capability& c) {
        if(family==Family::og) return c.og;
        if(family==Family::ng || family==Family::ae) return c.modern;
        return 0;
    }
    constexpr bool CompleteIds(Family family) {
        for(const auto& c:required) if(!SelectedId(family,c)) return false;
        return true;
    }
    // Only the OG call/layout contract is currently accepted. Future
    // families need independently verified layouts and equivalent refresh.
    constexpr bool LayoutVerified(Family family) { return family==Family::og; }
    template<class Version>
    constexpr bool Eligible(const Version& v) {
        const auto family=Select(v);
        return LayoutVerified(family) && CompleteIds(family);
    }
    // This is a private owner-QA admission, not a claim that the modern
    // gameplay ABI has passed runtime acceptance. Use the SDK's modern
    // layout families and require the complete native capability preflight.
    constexpr bool OwnerQAAdmitted(Family family) {
#ifdef K2040_QAM_MODERN_OWNER_QA
        return family==Family::ng || family==Family::ae;
#else
        (void)family;
        return false;
#endif
    }
    template<class Version>
    constexpr bool StartupEligible(const Version& v) {
        return Eligible(v) || OwnerQAAdmitted(Select(v));
    }
    template<class Resolve,class Validate>
    const Capability* FirstInvalid(Family family,Resolve resolve,Validate validate) {
        for(const auto& c:required) {
            const auto id=SelectedId(family,c);
            if(!id) return &c;
            const auto rva=resolve(id);
            if(!rva || !*rva || (family==Family::og && *rva!=c.ogRva) ||
               !validate(c,*rva)) return &c;
        }
        return nullptr;
    }
    struct Region {
        std::uintptr_t start{}, allocation{};
        std::size_t size{};
        bool image{}, committed{}, readable{}, executable{};
    };
    inline bool Contains(const Region& r,std::uintptr_t base,std::uintptr_t address,
                         std::size_t size,Access access) {
        if(!base || !size || !r.image || !r.committed || !r.readable ||
           r.allocation!=base || address<base || address<r.start) return false;
        const auto delta=address-r.start;
        if(delta>=r.size || size>r.size-delta) return false;
        return access==Access::code ? r.executable :
            !r.executable && address%alignof(std::uintptr_t)==0;
    }
    inline std::uintptr_t ImageAddress(std::uintptr_t base,std::size_t image,
        std::size_t rva,std::ptrdiff_t adjustment,std::size_t bytes) {
        if(!base || !rva || rva>=image || !bytes ||
           image>std::numeric_limits<std::uintptr_t>::max()-base) return 0;
        // Current contract has only zero and -8 adjustments.
        if(adjustment>0 || adjustment==std::numeric_limits<std::ptrdiff_t>::min()) return 0;
        const auto back=static_cast<std::size_t>(-adjustment);
        if(back>=rva) return 0;
        rva-=back;
        return bytes<=image-rva ? base+rva : 0;
    }
    template<class RegionAt,class ReadSlot>
    bool Mapped(const Capability& c,std::size_t rva,std::uintptr_t base,
                std::size_t image,RegionAt regionAt,ReadSlot readSlot) {
        const auto bytes=c.access==Access::code ? std::size_t{1} : sizeof(std::uintptr_t);
        const auto address=ImageAddress(base,image,rva,c.adjustment,bytes);
        if(!address || !Contains(regionAt(address),base,address,bytes,c.access)) return false;
        if(c.access!=Access::vtable) return true;
        // The first native virtual entry must also point into executable
        // game-image memory. This is a minimum check, not a full vtable ABI.
        const auto target=readSlot(address);
        return target>base && target-base<image &&
            Contains(regionAt(target),base,target,1,Access::code);
    }
}
