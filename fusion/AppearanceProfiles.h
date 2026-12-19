#pragma once
#include "QuickMenuAppearance.h"
#include <iomanip>
#include <sstream>
#include <locale>
#include <cmath>

namespace k2040::fusion_qam {
    inline constexpr std::array AllLayouts{Presentation::Cascade,Presentation::Horizontal,
        Presentation::Radial,Presentation::Hybrid,Presentation::Orbit,Presentation::Clock};
    inline void CopyAppearance(QuickMenuPreferences& dest,const QuickMenuPreferences& src) {
        dest.shortenClockLabels=src.shortenClockLabels;
        dest.menuDensity=src.menuDensity;
        dest.fusionCustomAppearance=src.fusionCustomAppearance;
        dest.fusionAutomaticInstalled=src.fusionAutomaticInstalled;
        dest.fusionFont=src.fusionFont;
        dest.fusionFontScale=src.fusionFontScale;
        dest.fusionOwnBackgroundOpacity=src.fusionOwnBackgroundOpacity;
        dest.fusionOwnForegroundOpacity=src.fusionOwnForegroundOpacity;
        dest.fusionBackgroundOpacity=src.fusionBackgroundOpacity;
        dest.fusionForegroundOpacity=src.fusionForegroundOpacity;
        dest.customText=src.customText; dest.customAccent=src.customAccent;
        dest.customPanel=src.customPanel; dest.customInstalled=src.customInstalled;
        dest.cascade=src.cascade;dest.horizontal=src.horizontal;dest.radial=src.radial;
        dest.hybrid=src.hybrid;dest.orbit=src.orbit;dest.clock=src.clock;
    }
    struct AppearanceProfile { std::string name; QuickMenuPreferences prefs; };
    inline bool ValidProfileName(std::string_view name) {
        return !name.empty()&&name.size()<=64&&name.find_first_not_of(" \t")!=std::string_view::npos&&
            std::none_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;});
    }
    inline bool ValidAppearance(const QuickMenuPreferences& p) {
        const auto color=[](const auto& s){return s.size()==7&&s.front()=='#'&&
            std::all_of(s.begin()+1,s.end(),[](unsigned char c){return std::isxdigit(c)!=0;});};
        const auto range=[](double v,double lo,double hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
        if(!color(p.customAccent)||!color(p.customText)||!color(p.customPanel)||!color(p.customInstalled)||
            !range(p.backgroundOpacity,.25,1)||!range(p.fusionBackgroundOpacity,0,1)||!range(p.fusionForegroundOpacity,0,1)||!range(p.fusionFontScale,.7,1.6)||
            p.fusionFont.empty()||p.fusionFont.size()>128||
            (p.menuDensity!="compact"&&p.menuDensity!="comfortable"&&p.menuDensity!="spacious")) return false;
        for(auto l:{p.cascade,p.horizontal,p.radial,p.hybrid,p.orbit,p.clock})
            if(!range(l.scale,.5,1.5)||!range(l.positionX,.05,.95)||!range(l.positionY,.05,.95)) return false;
        return true;
    }
    // Existing preferences document stores a bounded versioned string.
    // Profiles contain only appearance, never gameplay settings or IDs.
    inline std::string EncodeProfiles(const std::vector<AppearanceProfile>& profiles) {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out<<std::setprecision(17)<<"2 "<<profiles.size();
        for(const auto& profile:profiles) {
            const auto& p=profile.prefs;
            out<<' '<<std::quoted(profile.name)<<' '<<p.shortenClockLabels<<' '<<std::quoted(p.menuDensity)
                <<' '<<p.fusionCustomAppearance<<' '<<p.fusionAutomaticInstalled<<' '<<std::quoted(p.fusionFont)
                <<' '<<p.fusionFontScale<<' '<<p.backgroundOpacity<<' '<<std::quoted(p.customText)
                <<' '<<std::quoted(p.customAccent)<<' '<<std::quoted(p.customPanel)<<' '<<std::quoted(p.customInstalled);
            out<<' '<<p.fusionOwnBackgroundOpacity<<' '<<p.fusionOwnForegroundOpacity
                <<' '<<p.fusionBackgroundOpacity<<' '<<p.fusionForegroundOpacity;
            for(auto mode:AllLayouts) {
                const auto& l=LayoutFor(p,mode);
                out<<' '<<l.scale<<' '<<l.positionX<<' '<<l.positionY;
            }
        }
        return out.str();
    }
    inline std::optional<std::vector<AppearanceProfile>> DecodeProfiles(const std::string& data) {
        if(data.empty()) return std::vector<AppearanceProfile>{};
        if(data.size()>32768) return std::nullopt;
        std::istringstream in(data);
        in.imbue(std::locale::classic());
        int version=0; std::size_t count=0;
        if(!(in>>version>>count)||(version!=1&&version!=2)||count>24) return std::nullopt;
        std::vector<AppearanceProfile> result;
        result.reserve(count);
        for(std::size_t i=0;i<count;++i) {
            AppearanceProfile t;
            auto& p=t.prefs;
            if(!(in>>std::quoted(t.name)>>p.shortenClockLabels>>std::quoted(p.menuDensity)
                >>p.fusionCustomAppearance>>p.fusionAutomaticInstalled>>std::quoted(p.fusionFont)
                >>p.fusionFontScale>>p.backgroundOpacity>>std::quoted(p.customText)
                >>std::quoted(p.customAccent)>>std::quoted(p.customPanel)>>std::quoted(p.customInstalled))) return std::nullopt;
            if(version==2) {
                if(!(in>>p.fusionOwnBackgroundOpacity>>p.fusionOwnForegroundOpacity
                    >>p.fusionBackgroundOpacity>>p.fusionForegroundOpacity)) return std::nullopt;
            } else {
                p.fusionOwnBackgroundOpacity=p.fusionCustomAppearance;
                p.fusionBackgroundOpacity=p.backgroundOpacity;
            }
            for(auto mode:AllLayouts) {
                auto& l=LayoutFor(p,mode);
                if(!(in>>l.scale>>l.positionX>>l.positionY)) return std::nullopt;
            }
            if(!ValidProfileName(t.name)||!ValidAppearance(p)) return std::nullopt;
            const auto key=LowerAscii(t.name);
            if(std::any_of(result.begin(),result.end(),
                [&](const auto& existing){return LowerAscii(existing.name)==key;})) return std::nullopt;
            result.push_back(std::move(t));
        }
        in>>std::ws;
        if(!in.eof()) return std::nullopt;
        return result;
    }
}
