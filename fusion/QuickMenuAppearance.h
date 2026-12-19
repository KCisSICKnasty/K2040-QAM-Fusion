#pragma once
#include <cmath>
#include "UserSettings.h"
#include "QuickMenuLayoutPolicy.h"
#include <array>
#include <cctype>
#include <cstdlib>
#include <algorithm>
#include <string_view>
#include <unordered_map>

namespace k2040::fusion_qam {
    // All values in this object are presentation-only. No menu/option IDs,
    // underlying labels, inventory data or backend requests are modified.
    inline bool shortenNames=true;
    inline float densityFactor=.75F;
    inline float DensityFactor(std::string_view value) {
        return value=="spacious"?1.5F:value=="comfortable"?1.0F:.75F;
    }
    inline std::string LowerAscii(std::string text) {
        for(auto& c:text) if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
        return text;
    }
    inline bool WordByte(unsigned char c) { return c>=128 || std::isalnum(c); }
    inline std::string TrimLabel(std::string_view text) {
        const auto first=text.find_first_not_of(" \t\r\n_/:;-,");
        if(first==std::string::npos) return {};
        return std::string(text.substr(first,text.find_last_not_of(" \t\r\n_/:;-,")-first+1));
    }
    inline std::string CollapseSpace(std::string_view text) {
        std::string result;
        result.reserve(text.size());
        for(unsigned char c:text) {
            if(std::isspace(c)) { if(!result.empty()&&result.back()!=' ') result+=' '; }
            else result+=static_cast<char>(c);
        }
        if(!result.empty()&&result.back()==' ') result.pop_back();
        return result;
    }
    inline std::string SimplifyLabel(std::string label,std::string category,bool enabled) {
        if(!enabled) return label;
        auto phrase=LowerAscii(CollapseSpace(category));
        if(phrase.empty()) return label;
        const auto lastSpace=phrase.find_last_of(' ');
        const auto start=lastSpace==std::string::npos?0:lastSpace+1;
        auto last=phrase.substr(start),other=last;
        if(last.ends_with("ies")&&last.size()>4) other=last.substr(0,last.size()-3)+"y";
        else if(last.ends_with("ches")||last.ends_with("shes")||last.ends_with("sses")||last.ends_with("xes")||last.ends_with("zes")) other=last.substr(0,last.size()-2);
        else if(last.ends_with("s")&&!last.ends_with("ss")) other.pop_back();
        else if(last.size()>1&&last.back()=='y'&&std::string_view("bcdfghjklmnpqrstvwxz").find(last[last.size()-2])!=std::string_view::npos) other=last.substr(0,last.size()-1)+"ies";
        else if(last.ends_with("s")||last.ends_with("x")||last.ends_with("z")||last.ends_with("ch")||last.ends_with("sh")) other+="es";
        else other+="s";
        std::vector<std::string> phrases{phrase,phrase.substr(0,start)+other};
        if(phrase=="magazine"||phrase=="magazines") {phrases.emplace_back("mag");phrases.emplace_back("mags");}
        std::stable_sort(phrases.begin(),phrases.end(),[](const auto& a,const auto& b){return a.size()>b.size();});
        auto result=CollapseSpace(label);
        auto lower=LowerAscii(result);
        for(std::size_t pos=0;pos<result.size();) {
            bool removed=false;
            if(!pos||!WordByte(static_cast<unsigned char>(result[pos-1]))) {
                for(const auto& candidate:phrases) {
                    if(candidate.empty()||lower.compare(pos,candidate.size(),candidate)!=0) continue;
                    const auto end=pos+candidate.size();
                    if(end<result.size()&&WordByte(static_cast<unsigned char>(result[end]))) continue;
                    result.erase(pos,candidate.size());
                    lower.erase(pos,candidate.size());
                    removed=true;break;
                }
            }
            if(!removed) ++pos;
        }
        result=TrimLabel(CollapseSpace(result));
        lower=LowerAscii(result);
        return lower.empty()||lower=="no"||lower=="none"||lower=="without"?label:result;
    }
    inline std::string UncachedDisplayOption(const EcoMenuCategory& category,const EcoMenuOption& option) {
        if(option.label.empty()) return "Unnamed attachment";
        if(!shortenNames) return option.label;
        auto label=SimplifyLabel(option.label,category.label,true);
        if(label==option.label) return label;
        const auto key=LowerAscii(label);
        // Never introduce ambiguous identical short labels within one category.
        for(const auto& other:category.options) {
            if(other.optionIndex!=option.optionIndex&&Visible(other)&&
                LowerAscii(SimplifyLabel(other.label,category.label,true))==key)
                return option.label;
        }
        return label;
    }

    // One immutable menu frame shares shortened labels between surface
    // sizing, layout planning and drawing. No pointers or labels survive
    // the outer scope, so a rebuilt menu or renamed option cannot go stale.
    class DisplayLabelFrame {
        using Labels=std::unordered_map<const EcoMenuOption*,std::string>;
        struct Match {std::uint32_t id{};bool ambiguous{};};
        const EcoWeaponMenu* menu_;
        DisplayLabelFrame* previous_;
        bool enabled_;
        std::unordered_map<const EcoMenuCategory*,Labels> categories_;
        static inline thread_local DisplayLabelFrame* active_{};
        static Labels Build(const EcoMenuCategory& category) {
            Labels labels;
            labels.reserve(category.options.size());
            std::unordered_map<std::string,Match> matches;
            matches.reserve(category.options.size());
            for(const auto& option:category.options) {
                auto label=SimplifyLabel(option.label,category.label,true);
                if(Visible(option)) {
                    const auto [it,inserted]=matches.try_emplace(LowerAscii(label),Match{option.optionIndex,false});
                    if(!inserted&&it->second.id!=option.optionIndex) it->second.ambiguous=true;
                }
                labels.emplace(&option,std::move(label));
            }
            for(const auto& option:category.options) {
                auto& label=labels.at(&option);
                if(option.label.empty()) label="Unnamed attachment";
                else if(label!=option.label) {
                    const auto found=matches.find(LowerAscii(label));
                    if(found!=matches.end()&&(found->second.ambiguous||found->second.id!=option.optionIndex))
                        label=option.label;
                }
            }
            return labels;
        }
    public:
        explicit DisplayLabelFrame(const EcoWeaponMenu& menu)
            :menu_(&menu),previous_(active_),enabled_(shortenNames) {
            if(!previous_||previous_->menu_!=menu_||previous_->enabled_!=enabled_) active_=this;
        }
        ~DisplayLabelFrame(){active_=previous_;}
        DisplayLabelFrame(const DisplayLabelFrame&)=delete;
        DisplayLabelFrame& operator=(const DisplayLabelFrame&)=delete;
        static std::string Get(const EcoMenuCategory& category,const EcoMenuOption& option) {
            if(!shortenNames||!active_||!active_->enabled_) return UncachedDisplayOption(category,option);
            auto& cache=active_->categories_;
            auto it=cache.find(&category);
            if(it==cache.end()) {
                // A caller outside the scoped menu must not be cached.
                const auto& owned=active_->menu_->categories;
                if(std::none_of(owned.begin(),owned.end(),[&](const auto& c){return &c==&category;}))
                    return UncachedDisplayOption(category,option);
                it=cache.emplace(&category,Build(category)).first;
            }
            const auto found=it->second.find(&option);
            return found==it->second.end()?UncachedDisplayOption(category,option):found->second;
        }
    };
    inline std::string DisplayOption(const EcoMenuCategory& category,const EcoMenuOption& option) {
        return DisplayLabelFrame::Get(category,option);
    }
    template<class Preferences>
    inline auto& LayoutFor(Preferences& prefs,Presentation p) {
        switch(p) {
        case Presentation::Horizontal:return prefs.horizontal;
        case Presentation::Radial:return prefs.radial;
        case Presentation::Hybrid:return prefs.hybrid;
        case Presentation::Orbit:return prefs.orbit;
        case Presentation::Clock:return prefs.clock;
        default:return prefs.cascade;
        }
    }
    struct RailCard { float x,width,height; };
    // Original Prisma rail bows outward at its middle. Extend that
    // same shape smoothly across every visible row, not just ±2.
    inline float OrbitRailBend(float width,float unit) {
        return std::max(0.0F,std::min(width*.24F,46*unit));
    }
    inline RailCard FitOrbitArcCard(float width,float height,std::size_t index,std::size_t count,float unit) {
        const float bend=OrbitRailBend(width,unit);
        const float t=count>1?2*static_cast<float>(index)/static_cast<float>(count-1)-1:0;
        const float x=2*unit+bend*std::sqrt(std::max(0.0F,1-t*t));
        return {x,std::max(1.0F,width-bend-4*unit),height};
    }

}
