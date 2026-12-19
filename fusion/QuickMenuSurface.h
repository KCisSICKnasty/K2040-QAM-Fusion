#pragma once
#include "QuickMenuLayoutPolicy.h"
#include "QuickMenuCard.h"
#include "AdaptiveMenuGrid.h"
#include <imgui.h>

namespace k2040::fusion_qam {
    // ImGui needs a host surface for item IDs, input and clipping. The
    // surface itself is never visible: only the layout's own shapes/cards.
    constexpr ImGuiWindowFlags kQuickMenuSurfaceFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    inline ImVec2 SurfaceSize(Presentation mode, float scale, ImVec2 viewport,
        std::size_t rows,const EcoWeaponMenu* menu=nullptr) {
        ImVec2 size{650,650};
        switch (mode) {
        case Presentation::Cascade:
            size = {320, std::clamp(45.0F * static_cast<float>(rows) + 6.0F, 92.0F, 620.0F)};
            break;
        case Presentation::Horizontal: size = {960, 150}; break;
        case Presentation::Hybrid: size = {545, 365}; break;
        case Presentation::Orbit: size = {510, 365}; break;
        case Presentation::Clock: size = {650, 650}; break;
        default: break;
        }
        // Uniform shrink keeps wheels circular and layout proportions intact.
        const float factor = std::max(0.01F, std::min({scale,
            viewport.x*.94F/size.x, viewport.y*.91F/size.y}));
        ImVec2 result{size.x*factor,size.y*factor};
        if(menu) {
            const float u=CardUnit(),gap=3*u*densityFactor;
            if(mode==Presentation::Cascade) {
                const auto allocation=AllocateCascade(*menu,MeasureMenu(*menu),{viewport.x*.94F,viewport.y*.91F});
                result.x=std::min(viewport.x*.94F,std::ceil(allocation.categoryGroup+allocation.attachmentGroup+GridGap()+2*u));
                result.y=std::min(viewport.y*.91F,std::ceil(allocation.height+8*u));
            } else if(mode==Presentation::Horizontal) {
                float width=CategoryStripWidth(*menu),optionHeight=RowCardHeight(false);
                for(const auto& category:menu->categories) if(Visible(category)) {
                    width=std::max(width,OptionStripWidth(category));
                    optionHeight=std::max(optionHeight,OptionStripHeight(category));
                }
                result.x=std::min(viewport.x*.94F,std::ceil(width+4*u));
                const float limit=std::max(1.0F,result.x-4*u);
                const auto categoryCards=MeasureCategoryWidths(*menu);
                const auto catRows=HorizontalLineCount(categoryCards,limit);
                const float catHeight=HorizontalRowHeight(CategoryStripHeight(*menu),limit,categoryCards);
                std::size_t optionRows=1;
                for(const auto& category:menu->categories) if(Visible(category)) {
                    const auto cards=MeasureOptionWidths(category);
                    optionRows=std::max(optionRows,HorizontalLineCount(cards,limit));
                    optionHeight=std::max(optionHeight,HorizontalRowHeight(optionHeight,limit,cards));
                }
                result.y=std::min(viewport.y*.91F,std::ceil(GroupHeight(catRows,catHeight)+GroupHeight(optionRows,optionHeight)+2*CardGap()+4*u));
            } else if(mode==Presentation::Hybrid||mode==Presentation::Orbit) {
                const auto m=MeasureMenu(*menu);
                const float footprint=mode==Presentation::Hybrid?.74F:1.0F;
                const float wheelHeight=result.y;
                const float bar=ImGui::GetStyle().ScrollbarSize;
                const float railWidth=mode==Presentation::Orbit?m.optionWidth+bar+54*u:
                    ReserveAttachments(*menu,m.optionWidth,std::max(1.0F,viewport.x*.94F-wheelHeight*footprint-gap-4*u),
                        viewport.y*.91F-8*u).width;
                result.x=std::min(viewport.x*.94F,wheelHeight*footprint+gap+railWidth+4*u);
                float listHeight=wheelHeight;
                for(const auto& category:menu->categories) if(Visible(category))
                    listHeight=std::max(listHeight,CategoryListHeight(category,m.optionWidth)+4*u);
                result.y=std::min(viewport.y*.91F,listHeight);
            }
        }
        if(mode==Presentation::Horizontal&&!menu) {
            const float u=CardUnit();
            const auto& style=ImGui::GetStyle();
            const float rowsHeight=RowCardHeight(true)+RowCardHeight(false)+2*style.ScrollbarSize+4*u+
                3*style.ItemSpacing.y+ImGui::GetFrameHeight()+8*u;
            result.y=std::min(viewport.y*.91F,std::max(result.y,rowsHeight));
        }
        return result;
    }
    inline void SetSurface(ImVec2 viewport, ImVec2 size,float x=.5F,float y=.5F) {
        const auto clampCenter=[](float pos,float extent,float span) {
            return std::clamp(pos*extent,span*.5F,std::max(span*.5F,extent-span*.5F));
        };
        ImGui::SetNextWindowPos({clampCenter(x,viewport.x,size.x),clampCenter(y,viewport.y,size.y)},ImGuiCond_Always,{.5F,.5F});
        ImGui::SetNextWindowSize(size,ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.0F);
    }
    inline void BeginSurfaceStyle() {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0F);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize,0.0F);
    }
    inline void EndSurfaceStyle() { ImGui::PopStyleVar(3); }
}
