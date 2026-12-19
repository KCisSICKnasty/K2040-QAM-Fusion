#pragma once
#include <RE/Fallout.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

namespace k2040::rd_inventory {
    // Exact previously used engine function IDs, not a reconstructed
    // stack sum or the differently scoped TESObjectREFR::GetItemCount.
    inline std::uint32_t Count(const RE::BGSInventoryList* inventory,RE::TESBoundObject* object) {
        using Fn=std::uint32_t(*)(const RE::BGSInventoryList*,RE::TESBoundObject*);
        static const REL::Relocation<Fn> fn{REL::ID(894081,2194163)};
        return fn(inventory,object);
    }
    // Preserve the original explicit result-pointer ABI and ownership.
    // The pinned RD library exposes the same engine ID via an implicit
    // non-POD return buffer. Keep the existing QAM call shape here.
    inline RE::BGSObjectInstance* Equipped(RE::Actor* actor,RE::BGSObjectInstance* result,RE::BGSEquipIndex index) {
        using Fn=RE::BGSObjectInstance*(*)(RE::Actor*,RE::BGSObjectInstance*,RE::BGSEquipIndex);
        static const REL::Relocation<Fn> fn{REL::ID(1318331,2231089)};
        return fn(actor,result,index);
    }
    template<class Visit>
    void Keywords(const RE::BGSKeywordForm& form,Visit&& visit) {
        if(form.keywords) for(std::uint32_t i=0;i<form.numKeywords;++i)
            if(auto* keyword=form.keywords[i]) visit(keyword);
    }
    template<class Visit>
    void Forms(const RE::BGSListForm& list,Visit&& visit) {
        for(auto* form:list.arrayOfForms) if(form) visit(form);
        if(list.scriptAddedTempForms) for(auto id:*list.scriptAddedTempForms)
            if(auto* form=RE::TESForm::GetFormByID(id)) visit(form);
    }
    inline const char* FormTypeName(const RE::TESForm& form) {
        const auto entries=RE::TESForm::GetFormEnumString();
        return entries[static_cast<std::size_t>(form.GetFormType())].formString;
    }
}
