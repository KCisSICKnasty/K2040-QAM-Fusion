#pragma once
#include "RuntimeState.h"
#include <algorithm>
#include <cstddef>
#include <unordered_set>
#include <iterator>
#include <optional>
#include <string_view>

namespace k2040::fusion_qam {
    inline bool SameForm(const FormRef& a,const FormRef& b) {
        return a.formId==b.formId && a.persistentIdentityValid==b.persistentIdentityValid &&
            a.persistentKey==b.persistentKey;
    }
    inline bool StableForm(const FormRef& f) {
        return f.formId && f.persistentIdentityValid && !f.persistentKey.empty();
    }
    inline const FormRef& CategoryIdentity(const EcoMenuCategory& c) {
        if(StableForm(c.persistenceIdentity)) return c.persistenceIdentity;
        if(StableForm(c.optionFormList)) return c.optionFormList;
        return c.categoryMessage;
    }
    // A view ticket never identifies an arbitrary new weapon or a newly
    // generated category with a recycled positional index.
    inline bool SameBuilderStructure(const EcoWeaponMenu& a,const EcoWeaponMenu& b) {
        if(a.valid!=b.valid||!StableForm(a.weapon)||!SameForm(a.weapon,b.weapon)||
           a.runtimeGenerated!=b.runtimeGenerated||a.categories.size()!=b.categories.size()) return false;
        std::unordered_set<std::uint32_t> categories;
        categories.reserve(a.categories.size());
        for(std::size_t i=0;i<a.categories.size();++i) {
            const auto& x=a.categories[i];const auto& y=b.categories[i];
            if(!categories.insert(x.categoryIndex).second||x.categoryIndex!=y.categoryIndex||
               !SameForm(CategoryIdentity(x),CategoryIdentity(y))||x.options.size()!=y.options.size()) return false;
            std::unordered_set<std::uint32_t> options;
            options.reserve(x.options.size());
            for(std::size_t j=0;j<x.options.size();++j) {
                const auto& u=x.options[j];const auto& v=y.options[j];
                if(!options.insert(u.optionIndex).second||u.optionIndex!=v.optionIndex||!SameForm(u.omod,v.omod))
                    return false;
            }
        }
        return true;
    }
    template<class Items,class Index>
    auto FindUniqueBuilderItem(Items& items,std::uint32_t id,Index index) {
        auto found=std::find_if(items.begin(),items.end(),[&](const auto& item){return index(item)==id;});
        if(found==items.end() || std::find_if(std::next(found),items.end(),
            [&](const auto& item){return index(item)==id;})!=items.end()) return items.end();
        return found;
    }
    template<class Item,class Index>
    bool MoveBuilderItem(std::vector<Item>& items,std::uint32_t id,int direction,Index index) {
        if(direction!=-1&&direction!=1) return false;
        auto found=FindUniqueBuilderItem(items,id,index);
        if(found==items.end()) return false;
        if((direction==-1&&found==items.begin())||(direction==1&&std::next(found)==items.end())) return false;
        std::iter_swap(found,found+direction);
        return true;
    }
    struct BuilderRowKey {
        enum class Kind : std::uint32_t { Category, Attachment };
        Kind kind{};
        std::uint32_t category{}, option{};
        bool operator==(const BuilderRowKey&) const = default;
    };
    // Positional keys may be reused by a different weapon or regenerated
    // menu. Preserve selection only while both persistent identities match.
    inline bool SameBuilderWeapon(const EcoWeaponMenu& before,const EcoWeaponMenu& after) {
        return before.valid&&after.valid&&StableForm(before.weapon)&&
            SameForm(before.weapon,after.weapon)&&before.runtimeGenerated==after.runtimeGenerated;
    }
    inline void ReconcileBuilderSelection(const EcoWeaponMenu& before,const EcoWeaponMenu& after,
        std::optional<std::uint32_t>& category,std::optional<BuilderRowKey>& attachment) {
        if(!category||!SameBuilderWeapon(before,after)) {
            category.reset();attachment.reset();return;
        }
        const auto index=[](const auto& c){return c.categoryIndex;};
        const auto old=FindUniqueBuilderItem(before.categories,*category,index);
        const auto now=FindUniqueBuilderItem(after.categories,*category,index);
        if(old==before.categories.end()||now==after.categories.end()||
            !StableForm(CategoryIdentity(*old))||!SameForm(CategoryIdentity(*old),CategoryIdentity(*now))) {
            category.reset();attachment.reset();return;
        }
        if(!attachment) return;
        if(attachment->kind!=BuilderRowKey::Kind::Attachment||attachment->category!=*category) {
            attachment.reset();return;
        }
        const auto option=[](const auto& o){return o.optionIndex;};
        const auto a=FindUniqueBuilderItem(old->options,attachment->option,option);
        const auto b=FindUniqueBuilderItem(now->options,attachment->option,option);
        if(a==old->options.end()||b==now->options.end()||!StableForm(a->omod)||!SameForm(a->omod,b->omod))
            attachment.reset();
    }
    struct BuilderDragPayload {
        std::uint64_t generation{}, game{}, ticket{};
        BuilderRowKey row;
    };
    inline bool BuilderDropMatches(const BuilderDragPayload& drag,std::uint64_t generation,
        std::uint64_t game,std::uint64_t ticket,BuilderRowKey target) {
        return drag.generation==generation && drag.game==game && drag.ticket==ticket &&
            drag.row.kind==target.kind && drag.row!=target &&
            (target.kind==BuilderRowKey::Kind::Category || drag.row.category==target.category);
    }
    template<class Item,class Index>
    bool SwapBuilderItems(std::vector<Item>& items,std::uint32_t from,std::uint32_t to,Index index) {
        if(from==to) return false;
        auto a=FindUniqueBuilderItem(items,from,index), b=FindUniqueBuilderItem(items,to,index);
        if(a==items.end() || b==items.end()) return false;
        std::iter_swap(a,b);
        return true;
    }
    inline constexpr std::size_t BuilderLabelLimit=256;
    inline constexpr char BuilderHelp[]="Refresh equipped weapon; show or hide categories and attachments; rename, drag to reorder, reset order and names, export and import profiles; menu source, bracketed text and unsafe swaps.";
    inline bool ValidBuilderLabel(std::string_view value) {
        return value.size()<=BuilderLabelLimit && std::none_of(value.begin(),value.end(),[](unsigned char c){return c<32;});
    }
    // A long original name may be replaced, but never silently truncated.
    inline std::string_view BuilderRenameInitial(std::string_view original) {
        return original.size()<=BuilderLabelLimit ? original : std::string_view{};
    }
    inline bool BuilderRenameChanged(std::string_view original,std::string_view draft) {
        return draft!=BuilderRenameInitial(original) && ValidBuilderLabel(draft);
    }
}
