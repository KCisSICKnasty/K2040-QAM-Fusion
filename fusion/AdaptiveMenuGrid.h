#pragma once
#include "QuickMenuCard.h"

namespace k2040::fusion_qam {
    inline float menuLayoutScale=1.0F;
    inline float GridGap() {return CardGap()+2*CardUnit();}
    inline std::size_t ColumnCapacity(float width,float cardWidth) {
        const float gap=GridGap();
        return static_cast<std::size_t>(std::clamp(
            std::floor((width+gap)/(std::max(1.0F,cardWidth)+gap)),1.0F,3.0F));
    }
    inline float GroupWidth(std::size_t count,float cardWidth) {
        return count?count*cardWidth+(count-1)*GridGap():0;
    }
    inline ColumnPlan AttachmentColumns(const EcoMenuCategory& category,float width,float height,std::size_t limit) {
        const auto cards=MeasureVisibleCards(category.options,[](const auto& o){return o.optionIndex;},
            [&](const auto& option){return LabelCardHeight(DisplayOption(category,option),width,false);});
        return PlanMeasuredColumns(cards,width,height,limit,CardGap());
    }
    inline ColumnPlan CategoryColumns(const EcoWeaponMenu& menu,float width,float height,std::size_t limit) {
        const auto cards=MeasureVisibleCards(menu.categories,[](const auto& c){return c.categoryIndex;},
            [&](const auto& category){return LabelCardHeight(category.label,width,true);});
        return PlanMeasuredColumns(cards,width,height,limit,CardGap());
    }
    struct AttachmentAllocation {float width{},height{};std::size_t columns{1};};
    inline AttachmentAllocation ReserveAttachments(const EcoWeaponMenu& menu,float optionWidth,float availableWidth,float height) {
        const float u=CardUnit(),bar=ImGui::GetStyle().ScrollbarSize;
        const float room=std::max(1.0F,availableWidth-4*u-bar);
        const float width=std::min(optionWidth,room);
        const auto limit=ColumnCapacity(room,width);
        std::size_t count=1;
        float content=0;
        for(const auto& category:menu.categories) if(Visible(category)) {
            const auto plan=AttachmentColumns(category,width,height,limit);
            count=std::max(count,plan.columns.size());
            content=std::max(content,plan.contentHeight);
        }
        return {std::min(availableWidth,GroupWidth(count,width)+4*u+bar),
            std::min(height,content),count};
    }
    struct CascadeGrid {float categoryWidth{},categoryGroup{},attachmentGroup{},height{};std::size_t categories{1};};
    inline CascadeGrid AllocateCascade(const EcoWeaponMenu& menu,const MenuMetrics& metrics,ImVec2 available) {
        const float u=CardUnit(),bar=ImGui::GetStyle().ScrollbarSize,gap=GridGap();
        const float height=std::max(1.0F,available.y-8*u);
        const float catRoom=std::max(1.0F,available.x*.40F-4*u-bar);
        const float catWidth=std::min(metrics.categoryWidth,catRoom);
        const auto left=CategoryColumns(menu,catWidth,height,ColumnCapacity(catRoom,catWidth));
        const auto count=std::max(std::size_t{1},left.columns.size());
        const float group=GroupWidth(count,catWidth)+4*u+bar;
        const auto right=ReserveAttachments(menu,metrics.optionWidth,std::max(1.0F,available.x-group-gap-2*u),height);
        return {catWidth,group,right.width,std::max(1.0F,std::max(std::min(height,left.contentHeight),right.height)),count};
    }
    inline std::size_t HorizontalLineCount(const MeasuredCards& cards,float width) {
        return std::clamp(CountCardLines(cards,width,CardGap()),std::size_t{1},MaxGridLines);
    }
    inline float HorizontalRowHeight(float cardHeight,float width,const MeasuredCards& cards) {
        const bool wrapped=std::any_of(cards.begin(),cards.end(),[&](const auto& card){return card.length>width;});
        return wrapped?std::max(cardHeight,2*ImGui::GetFontSize()+2*VerticalPad()):cardHeight;
    }
    inline float GroupHeight(std::size_t rows,float rowHeight) {
        return rows*rowHeight+(rows?rows-1:0)*GridGap()+4*CardUnit();
    }
    // Shared vertical renderer: the category and wheel anchor does not
    // change with the active list. Each column has a common midpoint.
    template<class Measure,class Draw>
    void DrawColumnGroup(const char* id,const ColumnPlan& plan,float groupWidth,float height,
        Measure measure,Draw draw) {
        const float u=CardUnit(),gap=GridGap();
        const float visibleHeight=std::min(height,plan.contentHeight+4*u);
        if(ImGui::BeginChild(id,{groupWidth,std::max(1.0F,visibleHeight)},ImGuiChildFlags_None,
            ImGuiWindowFlags_NoBackground|(plan.scroll?0:ImGuiWindowFlags_NoScrollbar))) {
            const float contentHeight=plan.scroll?plan.contentHeight:std::max(0.0F,visibleHeight-4*u);
            for(std::size_t i=0;i<plan.columns.size();++i) {
                const auto& column=plan.columns[i];
                float y=2*u+std::max(0.0F,(contentHeight-column.width)*.5F);
                for(auto id:column.ids) {
                    ImGui::SetCursorPos({2*u+i*(plan.cardWidth+gap),y});
                    draw(id,plan.cardWidth);
                    y+=measure(id)+CardGap();
                }
            }
        }
        ImGui::EndChild();
    }
}
