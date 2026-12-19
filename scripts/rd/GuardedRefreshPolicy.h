#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

// Game-thread-only refresh policy for a previously committed attachment.
// This is an equipment recovery operation, never an attachment retry.
namespace k2040::guarded_refresh {
    enum class Equipment { target, empty, other };
    enum class Draw { holstered, drawn, transitioning };
    enum class Result { rejected, unchanged, restored, unsafe };
    struct Identity {
        std::uintptr_t player{}, process{}, inventory{}, weapon{}, stack{}, extra{};
        std::uint32_t stackIndex{}, equipIndex{};
        bool operator==(const Identity&) const = default;
        bool valid() const {
            return player && process && inventory && weapon && stack && extra && equipIndex<=1;
        }
    };
    struct State {
        Identity identity;
        std::vector<std::uint64_t> attachments;
        std::uint32_t count{}, ammo{}, loaded{}, capacity{}, inventoryAmmo{}, slotMask{};
        std::uintptr_t equipSlot{};
        Equipment equipment{Equipment::other};
        Draw draw{Draw::transitioning};
        bool locked{};
        std::uint16_t attachmentTemplate{};
        std::uintptr_t instanceData{};
        bool operator==(const State&) const = default;
    };
    inline bool Ready(const State& s) {
        return s.identity.valid() && s.instanceData && s.count==1 && !s.locked &&
            s.equipment==Equipment::target && s.slotMask && s.equipSlot &&
            s.ammo && s.capacity && s.loaded<=s.capacity && s.draw!=Draw::transitioning;
    }
    inline bool SameItem(const State& a,const State& b) {
        return a.identity==b.identity && a.instanceData==b.instanceData && a.attachments==b.attachments && a.attachmentTemplate==b.attachmentTemplate &&
            a.count==1 && b.count==1 && !a.locked && !b.locked;
    }
    inline bool SameEquipped(const State& a,const State& b) {
        return SameItem(a,b) && b.equipment==Equipment::target &&
            a.equipSlot==b.equipSlot && a.slotMask==b.slotMask &&
            a.ammo==b.ammo && a.capacity==b.capacity && a.inventoryAmmo==b.inventoryAmmo &&
            b.loaded<=b.capacity;
    }
    // One canonical sort preserves every packed index/rank and compares
    // form IDs without constructing and sorting a second vector.
    inline bool CanonicalAttachments(std::vector<std::uint64_t>& records,
            const std::vector<std::uint32_t>& sortedIds) {
        const auto id=[](std::uint64_t v){return static_cast<std::uint32_t>(v);};
        std::sort(records.begin(),records.end(),[&](auto a,auto b){
            return id(a)!=id(b)?id(a)<id(b):a<b;
        });
        return std::equal(records.begin(),records.end(),sortedIds.begin(),sortedIds.end(),
            [&](auto record,auto expected){return id(record)==expected;});
    }
    template<class Backend>
    std::optional<State> ObserveCurrent(Backend& backend) {
        if(!backend.current()) return std::nullopt;
        auto state=backend.observe();
        if(!state || !backend.current()) return std::nullopt;
        return state;
    }
    // Backend observes actual state, not engine boolean return values.
    // Once unequip has been issued, an unknown/changed state is unsafe.
    // No retry, force, lock repair, inventory write or attachment rollback.
    template<class Backend>
    Result Run(Backend& backend,const State& expected) {
        bool started=false;
        try {
            if(!Ready(expected)) return Result::rejected;
            auto now=ObserveCurrent(backend);
            if(!now || *now!=expected) return Result::rejected;
            started=true;
            backend.unequip();
            now=ObserveCurrent(backend);
            if(!now) return Result::unsafe;
            if(*now==expected) return Result::unchanged;
            if(!SameItem(expected,*now) || now->equipment!=Equipment::empty ||
               now->slotMask || now->equipSlot) return Result::unsafe;
            backend.equip();
            now=ObserveCurrent(backend);
            if(!now || !SameEquipped(expected,*now) || now->draw==Draw::transitioning)
                return Result::unsafe;
            if(now->loaded!=expected.loaded) {
                backend.setLoaded(expected.loaded);
                now=ObserveCurrent(backend);
                if(!now || !SameEquipped(expected,*now) || now->loaded!=expected.loaded ||
                    now->draw==Draw::transitioning) return Result::unsafe;
            }
            if(now->draw!=expected.draw) {
                backend.setDraw(expected.draw);
                now=ObserveCurrent(backend);
            }
            return now && *now==expected ? Result::restored : Result::unsafe;
        } catch(...) {
            return started ? Result::unsafe : Result::rejected;
        }
    }
}
