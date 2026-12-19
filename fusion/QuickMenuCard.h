#pragma once
#include <imgui.h>
#include "QuickMenuPalette.h"
#include "QuickMenuAppearance.h"
#include "CircularMenuGeometry.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>

namespace k2040::fusion_qam {
    // Match the original QAM CSS card dimensions and padding, with
    // native theme colors. Card geometry and hit boxes are identical.
    inline float CardUnit() {
        return std::max(.35F,ImGui::GetFontSize()/13.0F);
    }
    inline ImU32 CardColor(ImGuiCol index,float opacity) {
        auto color=ImGui::GetStyle().Colors[index];
        color.w=opacity;
        return ImGui::GetColorU32(color);
    }
    inline float CardGap() { return 3.0F*CardUnit()*densityFactor; }
    inline float VerticalPad() { return CardUnit()*(densityFactor<.9F?4.0F:densityFactor>1.2F?12.0F:7.0F); }
    inline float HorizontalPad(bool category) { return (category?5.0F:6.0F)*CardUnit()*densityFactor; }
    inline float RowCardHeight(bool) { return ImGui::GetFontSize()+2.0F*VerticalPad(); }
    inline float LabelCardWidth(const std::string& label,bool category) {
        return std::clamp(ImGui::CalcTextSize(label.c_str()).x+2*HorizontalPad(category)+2*CardUnit(),
            24*CardUnit(),(category?138:220)*CardUnit());
    }
    // Measure real labels at the active Fusion font size. Keep widths
    // consistent within a strip, but do not allocate long empty cards.
    struct MenuMetrics {
        float categoryWidth{}, optionWidth{};
        std::size_t categoryCount{}, maxOptions{};
    };
    inline MenuMetrics MeasureMenu(const EcoWeaponMenu& menu) {
        const float u=CardUnit();
        MenuMetrics m{24*u,24*u};
        for(const auto& category:menu.categories) {
            if(!Visible(category)) continue;
            ++m.categoryCount;
            m.categoryWidth=std::max(m.categoryWidth,
                LabelCardWidth(category.label,true));
            std::size_t count=0;
            for(const auto& option:category.options) {
                if(!Visible(option)) continue;
                ++count;
                m.optionWidth=std::max(m.optionWidth,
                    LabelCardWidth(DisplayOption(category,option),false));
            }
            m.maxOptions=std::max(m.maxOptions,count);
        }
        m.categoryWidth=std::min(m.categoryWidth,138*u);
        m.optionWidth=std::min(m.optionWidth,220*u);
        return m;
    }
    inline std::string CardLabel(std::string text,float width,bool twoLines) {
        if (ImGui::CalcTextSize(text.c_str()).x<=width) return text;
        // Keep words intact where a two-line card can hold them.
        std::string best;
        float narrow=FLT_MAX;
        if(twoLines) for(std::size_t i=1;i+1<text.size();++i) {
            if(text[i]!=' ') continue;
            const auto left=text.substr(0,i),right=text.substr(i+1);
            const float w=std::max(ImGui::CalcTextSize(left.c_str()).x,ImGui::CalcTextSize(right.c_str()).x);
            if(w<=width && w<narrow) { best=left+"\n"+right; narrow=w; }
        }
        if(!best.empty()) return best;
        while(!text.empty()) {
            auto n=text.size()-1;
            while(n && (static_cast<unsigned char>(text[n])&0xc0)==0x80) --n;
            text.resize(n);
            if(ImGui::CalcTextSize((text+"...").c_str()).x<=width) return text+"...";
        }
        return "";
    }
    inline float LabelCardHeight(const std::string& name,float width,bool category) {
        const auto label=CardLabel(name,std::max(1.0F,width-2*HorizontalPad(category)),true);
        return std::max(ImGui::GetFontSize(),ImGui::CalcTextSize(label.c_str()).y)+2*VerticalPad();
    }
    inline float CategoryWidth(const EcoMenuCategory& category) {
        return LabelCardWidth(category.label,true);
    }
    inline float OptionWidth(const EcoMenuCategory& category,const EcoMenuOption& option) {
        return LabelCardWidth(DisplayOption(category,option),false);
    }
    inline MeasuredCards MeasureCategoryWidths(const EcoWeaponMenu& menu) {
        return MeasureVisibleCards(menu.categories,[](const auto& c){return c.categoryIndex;},
            [](const auto& c){return CategoryWidth(c);});
    }
    inline MeasuredCards MeasureOptionWidths(const EcoMenuCategory& category) {
        return MeasureVisibleCards(category.options,[](const auto& o){return o.optionIndex;},
            [&](const auto& o){return OptionWidth(category,o);});
    }
    inline float CategoryListWidth(const EcoMenuCategory& category) {
        float width=24*CardUnit();
        for(const auto& option:category.options) if(Visible(option)) width=std::max(width,OptionWidth(category,option));
        return width;
    }
    inline float CategoryListHeight(const EcoMenuCategory& category,float width) {
        float height=0;
        for(const auto& option:category.options) if(Visible(option))
            height+=LabelCardHeight(DisplayOption(category,option),width,false)+CardGap();
        return std::max(RowCardHeight(false),height);
    }
    struct SplitAllocation { float wheel{},listWidth{},wheelX{},listX{}; };
    inline SplitAllocation AllocateOrbit(const MenuMetrics& metrics,ImVec2 available) {
        const float u=CardUnit(),gap=CardGap(),bar=ImGui::GetStyle().ScrollbarSize;
        constexpr float footprint=1.0F;
        const float list=std::max(1.0F,std::min(metrics.optionWidth+bar+54*u,available.x*.48F));
        const float wheel=std::max(1.0F,std::min(available.y-4*u,(available.x-list-gap-4*u)/footprint));
        const float total=wheel*footprint+gap+list;
        const float x=std::max(0.0F,(available.x-total)*.5F);
        return {wheel,list,x,x+wheel*footprint+gap};
    }
    inline std::size_t RailCapacity(float height,float rowHeight) {
        const auto count=std::max(1,static_cast<int>(std::floor((height+CardGap())/(rowHeight+CardGap()))));
        return static_cast<std::size_t>(count);
    }
    inline float CategoryStripWidth(const EcoWeaponMenu& menu) {
        float total=0;
        for(const auto& category:menu.categories) if(Visible(category)) total+=CategoryWidth(category)+CardGap();
        return std::max(1.0F,total-CardGap());
    }
    inline float CategoryStripHeight(const EcoWeaponMenu& menu) {
        float height=RowCardHeight(true);
        for(const auto& category:menu.categories) if(Visible(category))
            height=std::max(height,LabelCardHeight(category.label,CategoryWidth(category),true));
        return height;
    }
    inline float OptionStripWidth(const EcoMenuCategory& category) {
        float total=0;
        for(const auto& option:category.options) if(Visible(option)) total+=OptionWidth(category,option)+CardGap();
        return std::max(1.0F,total-CardGap());
    }
    inline float OptionStripHeight(const EcoMenuCategory& category) {
        float height=RowCardHeight(false);
        for(const auto& option:category.options) if(Visible(option))
            height=std::max(height,LabelCardHeight(DisplayOption(category,option),OptionWidth(category,option),false));
        return height;
    }
    inline bool QuickMenuCard(const char* id,const std::string& name,ImVec2 size,
        bool selected,bool installed,bool actionable,bool category) {
        const float u=CardUnit();
        const bool arrow=name=="<"||name==">";
        const float pad=arrow?2*u:HorizontalPad(category);
        if(size.x<=0) size.x=ImGui::GetContentRegionAvail().x;
        const auto origin=ImGui::GetCursorScreenPos();
        ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(0,0,0,0));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0.0F);
        // Keep installed/unavailable cards informative and hoverable, but
        // refuse their activation exactly as the previous renderer did.
        ImGui::BeginDisabled(!actionable);
        const bool clicked=ImGui::Button(id,size);
        const bool hovered=ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        ImGui::EndDisabled();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        auto* dl=ImGui::GetWindowDrawList();
        const auto end=ImVec2(origin.x+size.x,origin.y+size.y);
        const bool active=selected||(hovered&&actionable)||ImGui::IsItemFocused();
        const float rounding=ImGui::GetStyle().FrameRounding;
        if(nativeCardFrame)
            nativeCardFrame(dl,origin,end,MenuFill(active,installed),MenuEdge(active,installed),active||installed);
        else {
            dl->AddRectFilled(origin,end,MenuFill(active,installed),rounding);
            dl->AddRect(origin,end,MenuEdge(active,installed),rounding,0,active||installed?1.5F*u:1.0F);
        }
        // Availability details belong in hover tooltips.
        const auto label=CardLabel(name,std::max(1.0F,size.x-pad*2),
            size.y+.01F>=2*ImGui::GetFontSize()+2*VerticalPad());
        const auto ts=ImGui::CalcTextSize(label.c_str());
        const float y=origin.y+std::max(0.0F,(size.y-ts.y)*.5F);
        dl->PushClipRect({origin.x+pad,origin.y+u},{end.x-pad,end.y-u},true);
        dl->AddText({arrow?origin.x+(size.x-ts.x)*.5F:origin.x+pad,y},MenuInk(active,installed,actionable),label.c_str());
        dl->PopClipRect();
        // A single outline communicates focus/installed state.
        return clicked&&actionable;
    }
}
