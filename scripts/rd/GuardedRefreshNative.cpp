// Native guarded refresh. Explicit diagnostic or owner-QA builds only.
#if !defined(K2040_REFRESH_DIAGNOSTIC_COMPILE) && !defined(K2040_QAM_MODERN_OWNER_QA)
#error "Guarded refresh is not admitted for gameplay yet"
#endif
#include "GuardedRefreshNative.h"
#include "RDStartupGate.h"
#include "RDInventoryAdapter.h"
#include "RuntimeState.h"
#include <algorithm>
#include <cstring>
#include <functional>
#include <utility>

namespace k2040::guarded_refresh {
namespace {
    template<class T> std::uintptr_t Token(const T* p) {
        return reinterpret_cast<std::uintptr_t>(p);
    }
    std::uintptr_t Vtable(const void* object) {
        std::uintptr_t table{};
        if(object) std::memcpy(&table,object,sizeof(table));
        return table;
    }
    // Function-level resolution is independent of the executable patch.
    // Admission also requires the applicable native ABI contract.
    struct NativeAddresses {
        std::uintptr_t manager{}, equip{}, unequip{}, setAmmo{}, weaponDataTable{}, instanceTable{}, playerTable{};
        bool complete() const {
            return manager && equip && unequip && setAmmo &&
                weaponDataTable && instanceTable && playerTable;
        }
    };
    NativeAddresses ResolveAddresses() {
        const auto& module=REL::Module::get();
        const auto family=rd_runtime::Select(module.version());
        if(!IsGuardedFamily(family)) return {};
        const auto bindings=CollectGuardedBindings([](std::uint64_t id) {
            return REL::IDDatabase::get().resolve(id,REL::IDResolveMode::kRuntimeOnly);
        },[&](const Capability& c,std::size_t rva) {
            return rd_runtime::Mapped(c,rva,module.base(),module.image_size(),
                rd_startup::GameRegion,[](std::uintptr_t a){return *reinterpret_cast<const std::uintptr_t*>(a);});
        });
        if(!bindings.complete()) {
            char message[128]{};
            std::snprintf(message,sizeof(message),"Guarded refresh capability rejected: %llu",
                static_cast<unsigned long long>(bindings.missing));
            rd_startup::Report(message);
            return {};
        }
        const auto address=[&](std::uint64_t id){return module.base()+bindings.rva(id);};
        NativeAddresses result{address(4798287),address(2231392),address(2231395),
            address(2229952),address(1527616),address(872967),address(1400465)};
        if(!result.complete()) return {};
        const auto draw=ValidateDrawEntry(bindings.rva(1400465),module.base(),module.image_size(),
            rd_startup::GameRegion,[](std::uintptr_t a){return *reinterpret_cast<const std::uintptr_t*>(a);});
        if(const auto* error=DrawEntryError(draw)) {
            rd_startup::Report(error);
            return {};
        }
        // Mapping success alone is never gameplay acceptance. Only an
        // explicitly requested owner QA build may exercise the modern candidate.
        if(Assess(family,bindings,rd_runtime::LayoutVerified(family) ||
                rd_runtime::OwnerQAAdmitted(family))!=Admission::ready) {
            rd_startup::Report("Guarded refresh native ABI contract is not verified");
            return {};
        }
        return result;
    }
    // The owner supplies a current-game/task guard. No saved pointer escapes
    // this synchronous scope, and no queued follow-up can replay an equip.
    class Backend {
        RE::PlayerCharacter* player_;
        RE::TESObjectWEAP* weapon_;
        RE::BGSInventoryList* inventory_;
        RE::AIProcess* process_;
        RE::MiddleHighProcessData* middleHigh_;
        RE::ActorEquipManager* manager_;
        const RE::BGSEquipSlot* slot_{};
        RE::BGSEquipIndex index_{};
        RE::BGSObjectInstance instance_{};
        RE::BSTSmartPointer<RE::BGSInventoryItem::Stack> stack_{};
        RE::BSTSmartPointer<RE::ExtraDataList> extra_{};
        RE::TESAmmo* ammo_{};
        NativeAddresses addresses_;
        const std::function<bool()>& gameCurrent_;
        std::uint32_t expectedWeapon_{};
        std::uint32_t expectedIndex_{};
        std::vector<std::uint32_t> expectedMods_;
        std::uint32_t expectedCapacity_{};
        std::uint32_t expectedAmmo_{};
        std::uint32_t expectedRawCount_{};
        bool valid_{};

        RE::ActorEquipManager* manager() const {
            return *reinterpret_cast<RE::ActorEquipManager* const*>(addresses_.manager);
        }
        // Verify exact live slot and data class before reading or writing ammo.
        bool observeEquipment(State& state, bool initial,const RE::TBO_InstanceData* stackInstance) {
            RE::BSAutoLock lock(middleHigh_->equippedItemsLock);
            unsigned matches=0;
            bool otherWeapon=false;
            for(const auto& item:middleHigh_->equippedItems) {
                if(!item.item.object) continue;
                if(item.item.object!=weapon_ || item.equipIndex.index!=index_.index) {
                    if(item.item.object->GetFormType()==weapon_->GetFormType() ||
                       item.equipIndex.index==index_.index) otherWeapon=true;
                    continue;
                }
                ++matches;
                if(matches!=1 || !item.equipSlot || !item.data || !item.item.instanceData || item.item.instanceData.get()!=stackInstance ||
                    Vtable(item.data.get())!=addresses_.weaponDataTable ||
                    Vtable(item.item.instanceData.get())!=addresses_.instanceTable) return false;
                const auto* data=static_cast<const RE::EquippedWeaponData*>(item.data.get());
                const auto* info=static_cast<const RE::TESObjectWEAP::InstanceData*>(item.item.instanceData.get());
                if(!data->ammo || data->ammo!=info->ammo || (!initial && data->ammo!=ammo_)) return false;
                if(initial) {
                    slot_=item.equipSlot;
                    instance_=item.item;
                    ammo_=data->ammo;
                }
                state.equipSlot=Token(item.equipSlot);
                state.loaded=data->ammoCount;
                state.ammo=data->ammo->GetFormID();
                state.capacity=info->ammoCapacity;
            }
            if(otherWeapon || matches>1) return false;
            state.equipment=matches?Equipment::target:Equipment::empty;
            return !initial || matches==1;
        }
        std::optional<State> read(bool initial) {
            if(!current()) return std::nullopt;
            State state;
            // Expected raw count already agrees with a resolved vector;
            // allocate once, before taking the engine inventory lock.
            state.attachments.reserve(expectedMods_.size());
            state.identity={Token(player_),Token(process_),Token(inventory_),Token(weapon_),0,0,
                expectedIndex_,index_.index};
            RE::BSTSmartPointer<RE::TBO_InstanceData> stackInstance;
            // For this first candidate, reject every duplicate base-form stack,
            // not just a duplicate worn stack. Never select by base form alone.
            {
                RE::BSAutoReadLock lock(inventory_->rwLock);
                unsigned matches=0;
                for(auto& item:inventory_->data) {
                    if(item.object!=weapon_) continue;
                    for(auto* stack=item.stackData.get();stack;stack=stack->nextStack.get()) {
                        if(++matches!=1 || stack->GetCount()!=1 || !stack->extra) return std::nullopt;
                        if(initial && !stack_) {stack_=item.stackData;extra_=stack->extra;}
                        if(stack!=stack_.get() || stack->extra.get()!=extra_.get()) return std::nullopt;
                        state.identity.stack=Token(stack);
                        state.identity.extra=Token(stack->extra.get());
                        state.count=stack->GetCount();
                        state.slotMask=stack->flags.underlying()&7u;
                        state.locked=stack->flags.any(RE::BGSInventoryItem::Stack::Flag::kEquipStateLocked);
                        const auto* instance=stack->extra->GetByType<RE::ExtraInstanceData>();
                        if(!instance || instance->base!=weapon_ || !instance->data) return std::nullopt;
                        stackInstance=instance->data;
                        state.instanceData=Token(stackInstance.get());
                        auto* mods=stack->extra->GetByType<RE::BGSObjectInstanceExtra>();
                        if(!mods || !mods->values) return std::nullopt;
                        state.attachmentTemplate=mods->itemIndex;
                        const auto values=mods->GetIndexData();
                        if(values.size()!=expectedRawCount_) return std::nullopt;
                        for(const auto& entry:values) {
                            if(entry.disabled) return std::nullopt;
                            state.attachments.push_back(std::uint64_t{entry.objectID} |
                                (std::uint64_t{entry.index}<<32) | (std::uint64_t{entry.rank}<<40));
                        }
                    }
                }
                if(matches!=1) return std::nullopt;
            }
            if(!CanonicalAttachments(state.attachments,expectedMods_) || !current() ||
                !observeEquipment(state,initial,stackInstance.get())) return std::nullopt;
            if(state.equipment==Equipment::empty && stackInstance.get()!=instance_.instanceData.get())
                return std::nullopt;
            if((state.equipment==Equipment::target)!=(state.slotMask!=0)) return std::nullopt;
            if(!ammo_ || !current()) return std::nullopt;
            state.inventoryAmmo=rd_inventory::Count(inventory_,ammo_);
            if(!current()) return std::nullopt;
            const auto draw=player_->weaponState;
            state.draw=draw==RE::WEAPON_STATE::kDrawn?Draw::drawn:
                draw==RE::WEAPON_STATE::kSheathed?Draw::holstered:Draw::transitioning;
            if(state.equipment==Equipment::target &&
                (state.ammo!=expectedAmmo_ || state.capacity!=expectedCapacity_)) return std::nullopt;
            return state;
        }
    public:
        Backend(RE::PlayerCharacter* player,RE::TESObjectWEAP* weapon,
                const EquippedWeaponInfo& expected,NativeAddresses addresses,
                const std::function<bool()>& currentGame)
            :player_(player),weapon_(weapon),inventory_(player->inventoryList),
             process_(player->currentProcess),middleHigh_(process_?process_->middleHigh:nullptr),
             manager_(*reinterpret_cast<RE::ActorEquipManager* const*>(addresses.manager)),
             addresses_(addresses),gameCurrent_(currentGame),
             expectedWeapon_(expected.weapon.formId),expectedIndex_(expected.equippedInventoryStackIndex) {
            index_.index=expected.equippedSlotIndex;
            acceptExpected(expected);
        }
        void acceptExpected(const EquippedWeaponInfo& expected) {
            expectedMods_.clear();
            expectedMods_.reserve(expected.installedObjectInstanceMods.size());
            for(const auto& mod:expected.installedObjectInstanceMods) expectedMods_.push_back(mod.formId);
            std::sort(expectedMods_.begin(),expectedMods_.end());
            expectedCapacity_=expected.liveWeaponInstanceData.ammoCapacity;
            expectedAmmo_=expected.liveWeaponInstanceData.ammo.formId;
            expectedRawCount_=expected.installedObjectInstanceRawCount;
            valid_=expected.hasWeapon && expected.weapon.formId==expectedWeapon_ &&
                expected.equippedInventoryStackFound && expected.equippedInventoryStackIndex==expectedIndex_ &&
                expected.equippedInventoryStackCount==1 && expectedIndex_==0 &&
                expected.equippedInstanceDataPresent && expected.liveWeaponInstanceData.present &&
                expectedMods_.size()==expectedRawCount_ &&
                expected.installedObjectInstanceResolvedCount==expectedRawCount_ &&
                expectedAmmo_ && expectedCapacity_ && expected.equippedSlotIndex==index_.index &&
                index_.index<=1;
        }

        bool current() const {
            return valid_ && gameCurrent_ && gameCurrent_() && inventory_ && process_ &&
                RE::PlayerCharacter::GetSingleton()==player_ && player_->inventoryList==inventory_ &&
                player_->currentProcess==process_ && middleHigh_ && process_->middleHigh==middleHigh_ &&
                weapon_->GetFormID()==expectedWeapon_ && Vtable(player_)==addresses_.playerTable &&
                manager_ && manager()==manager_;
        }
        std::optional<State> capture() {return read(true);}
        std::optional<State> captureCommitted(const EquippedWeaponInfo& committed) {
            // Keep the original retained stack/extra identity across the
            // original mutation; only its committed instance data may change.
            acceptExpected(committed);
            return read(true);
        }
        std::optional<State> observe() {return read(false);}
        void unequip() {
            if(!current()) return;
            using Fn=bool(*)(RE::ActorEquipManager*,RE::Actor*,const RE::BGSObjectInstance*,
                std::uint32_t,const RE::BGSEquipSlot*,std::uint32_t,bool,bool,bool,bool,const RE::BGSEquipSlot*);
            (void)reinterpret_cast<Fn>(addresses_.unequip)(manager_,player_,&instance_,1,slot_,expectedIndex_,
                false,false,false,true,nullptr);
        }
        void equip() {
            if(!current()) return;
            using Fn=bool(*)(RE::ActorEquipManager*,RE::Actor*,const RE::BGSObjectInstance&,
                std::uint32_t,std::uint32_t,const RE::BGSEquipSlot*,bool,bool,bool,bool,bool);
            (void)reinterpret_cast<Fn>(addresses_.equip)(manager_,player_,instance_,expectedIndex_,1,slot_,
                false,false,false,true,false);
        }
        void setLoaded(std::uint32_t count) {
            if(!current()) return;
            // Pinned original declaration and AE machine code both identify
            // this setter; it changes loaded count, not the ammo inventory.
            using Fn=void(*)(RE::Actor*,RE::BGSEquipIndex,std::uint32_t);
            reinterpret_cast<Fn>(addresses_.setAmmo)(player_,index_,count);
        }
        void setDraw(Draw draw) {
            if(current()) player_->DrawWeaponMagicHands(draw==Draw::drawn);
        }
    };
}
    // The same orchestration used by the
    // fixture now calls the real original transaction and native backend.
    Outcome ExecuteNativeCandidate(AttachmentMutationRequest request,
            const std::function<bool()>& sessionCurrent,
            const std::function<bool()>& cheatMode,
            const std::function<bool()>& gameCurrent,
            const std::function<bool()>& generationCurrent) {
        try {
            if(!sessionCurrent || !cheatMode || !gameCurrent || !generationCurrent ||
               !generationCurrent() || !gameCurrent() ||
               !sessionCurrent() || cheatMode()!=request.cheatMode) return Refused();
            const auto addresses=ResolveAddresses();
            if(!addresses.complete()) return Refused();
            const auto before=GetEquippedWeaponInfo();
            if(!gameCurrent() || !sessionCurrent() ||
                before.weapon.formId!=request.expectedWeaponFormId) return Refused();
            auto* player=RE::PlayerCharacter::GetSingleton();
            auto* weapon=RE::TESForm::GetFormByID<RE::TESObjectWEAP>(request.expectedWeaponFormId);
            if(!player || !weapon) return Refused();
            Backend backend(player,weapon,before,addresses,gameCurrent);
            return Execute(backend,std::move(request),sessionCurrent,cheatMode,gameCurrent,generationCurrent);
        } catch(...) {
            return Refused(); // Execute handles exceptions after transaction entry.
        }
    }
}
