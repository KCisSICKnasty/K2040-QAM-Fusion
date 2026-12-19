#include "QuickMenuRenderer.h"
#include "CircularMenuRenderer.h"
#include "QuickMenuCard.h"
#include "AdaptiveMenuGrid.h"
#include <imgui.h>

namespace k2040::fusion_qam {
    namespace {
        void DrawCategory(const EcoMenuCategory& category,
            std::optional<std::uint32_t>& selected, float measuredWidth) {
            ImGui::PushID(static_cast<int>(category.categoryIndex));
            const auto display = category.label.empty() ? std::string("Unnamed category") : category.label;
            const float width=measuredWidth>0?measuredWidth:ImGui::GetContentRegionAvail().x;
            const ImVec2 size{width,LabelCardHeight(display,width,true)};
            if (QuickMenuCard("###category",display,size,selected==category.categoryIndex,false,true,true))
                selected=category.categoryIndex;
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", display.c_str());
            ImGui::PopID();
        }
        void DrawOption(const EcoMenuCategory& category, const EcoMenuOption& option,
            bool cheat, const SelectAttachment& select,
            std::optional<std::uint32_t>* cursor, float measuredWidth) {
            if (!Visible(option)) return;
            ImGui::PushID(static_cast<int>(category.categoryIndex));
            ImGui::PushID(static_cast<int>(option.optionIndex));
            const bool installed = Installed(option);
            const bool actionable = Actionable(option);
            const auto name = option.label.empty() ? std::string("Unnamed attachment") : option.label;
            const bool focused = cursor && *cursor == option.optionIndex;
            const auto label=DisplayOption(category,option);
            const float width=measuredWidth>0?measuredWidth:ImGui::GetContentRegionAvail().x;
            const ImVec2 size{width,LabelCardHeight(label,width,false)};
            if (QuickMenuCard("###option",label,size,focused,installed,actionable,false)) {
                if (cursor) *cursor=option.optionIndex;
                select(category.categoryIndex,option.optionIndex);
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                if (installed) ImGui::SetTooltip("%s — Installed", name.c_str());
                else if (!actionable) ImGui::SetTooltip("%s: %s", name.c_str(), option.status.c_str());
                else if (!cheat && option.hasLooseMod) ImGui::SetTooltip("%s — Uses 1 loose mod", name.c_str());
                else ImGui::SetTooltip("%s", name.c_str());
            }
            ImGui::PopID();
            ImGui::PopID();
        }
        template<class DrawItems>
        void HorizontalGrid(const char* id,const char* title,const MeasuredCards& cards,
            std::optional<std::uint32_t>& selected,std::size_t reservedRows,float cardHeight,
            DrawItems&& draw) {
            ImGui::PushID(id);
            const float u=CardUnit(),gap=GridGap(),available=ImGui::GetContentRegionAvail().x;
            const float arrowWidth=std::min(18*u,available*.15F);
            auto rows=PackMeasuredCardLines(cards,std::max(1.0F,available-4*u),CardGap());
            const bool pager=rows.size()>MaxGridLines;
            const float nav=pager?2*(arrowWidth+gap):0;
            const float limit=std::max(1.0F,available-nav-4*u);
            if(pager) rows=PackMeasuredCardLines(cards,limit,CardGap());
            const auto currentPage=[&] {
                for(std::size_t i=0;i<rows.size();++i) if(RowIndex(rows[i].ids,selected)) return i/MaxGridLines;
                return std::size_t{0};
            };
            const auto count=(rows.size()+MaxGridLines-1)/MaxGridLines;
            const float rowHeight=HorizontalRowHeight(cardHeight,limit,cards);
            const float h=GroupHeight(std::max(std::size_t{1},reservedRows),rowHeight);
            const auto start=ImGui::GetCursorPos();
            if(pager) {
                const auto page=currentPage();
                ImGui::SetCursorPos({start.x+u,start.y+(h-rowHeight)*.5F});
                if(QuickMenuCard("###previous","<",{arrowWidth,rowHeight},false,false,page>0,true))
                    selected=rows[(page-1)*MaxGridLines].ids.front();
                if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Previous %s page",title);
                ImGui::SetCursorPos({start.x+available-arrowWidth-u,start.y+(h-rowHeight)*.5F});
                if(QuickMenuCard("###next",">",{arrowWidth,rowHeight},false,false,page+1<count,true))
                    selected=rows[(page+1)*MaxGridLines].ids.front();
                if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Next %s page",title);
            }
            ImGui::SetCursorPos({start.x+nav*.5F,start.y});
            if(ImGui::BeginChild("row",{available-nav,h},ImGuiChildFlags_None,
                ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)) {
                const auto first=currentPage()*MaxGridLines;
                const auto last=std::min(first+MaxGridLines,rows.size());
                for(std::size_t i=first;i<last;++i) {
                    ImGui::SetCursorPos({std::max(0.0F,(available-nav-rows[i].width)*.5F),
                        2*u+(i-first)*(rowHeight+gap)});
                    draw(rows[i].ids,limit);
                }
            }
            ImGui::EndChild();
            ImGui::PopID();
        }

    }

    void DrawQuickMenuLayout(Presentation presentation, const EcoWeaponMenu& menu,
        bool cheat, std::optional<std::uint32_t>& selected, HorizontalCursor& cursor,
        const SelectAttachment& select) {
        DisplayLabelFrame labels(menu);
        if (presentation != Presentation::Cascade && presentation != Presentation::Horizontal) {
            DrawCircularMenu(presentation, menu, cheat, selected, cursor, select);
            return;
        }

        if (!ResolveCategory(menu, selected)) {
            ImGui::TextUnformatted("No attachment category is available.");
            return;
        }
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{CardGap(),CardGap()});
        if (presentation == Presentation::Cascade) {
            const auto metrics=MeasureMenu(menu);
            const auto start=ImGui::GetCursorPos(),avail=ImGui::GetContentRegionAvail();
            const float u=CardUnit(),gap=GridGap(),bar=ImGui::GetStyle().ScrollbarSize;
            const float height=std::max(1.0F,avail.y-4*u);
            const auto allocation=AllocateCascade(menu,metrics,avail);
            const auto left=CategoryColumns(menu,allocation.categoryWidth,height-4*u,allocation.categories);
            const auto leftHeight=std::min(height,left.contentHeight+4*u);
            const auto catMeasure=[&](auto id) {
                for(const auto& entry:menu.categories) if(entry.categoryIndex==id)
                    return LabelCardHeight(entry.label,allocation.categoryWidth,true);
                return RowCardHeight(true);
            };
            ImGui::SetCursorPos({start.x+u,start.y+(avail.y-leftHeight)*.5F});
            DrawColumnGroup("categories",left,allocation.categoryGroup,height,catMeasure,[&](auto id,float width) {
                for(const auto& entry:menu.categories) if(entry.categoryIndex==id) {
                    DrawCategory(entry,selected,width);break;
                }
            });
            if(const auto* active=ResolveCategory(menu,selected)) {
                const float group=allocation.attachmentGroup;
                const float width=std::max(1.0F,std::min(metrics.optionWidth,group-bar-4*u));
                const auto right=AttachmentColumns(*active,width,height-4*u,ColumnCapacity(group-bar-4*u,width));
                const float rightHeight=std::min(height,right.contentHeight+4*u);
                ImGui::SetCursorPos({start.x+u+allocation.categoryGroup+gap,start.y+(avail.y-rightHeight)*.5F});
                ImGui::PushID(static_cast<int>(active->categoryIndex));
                DrawColumnGroup("attachments",right,group,height,[&](auto id) {
                    for(const auto& entry:active->options) if(entry.optionIndex==id)
                        return LabelCardHeight(DisplayOption(*active,entry),width,false);
                    return RowCardHeight(false);
                },[&](auto id,float w) {
                    for(const auto& entry:active->options) if(entry.optionIndex==id) {
                        DrawOption(*active,entry,cheat,select,nullptr,w);break;
                    }
                });
                ImGui::PopID();
            }
        } else {
            const float limit=std::max(1.0F,ImGui::GetContentRegionAvail().x-4*CardUnit());
            const auto categoryCards=MeasureCategoryWidths(menu);
            HorizontalGrid("categories","categories",categoryCards,selected,
                HorizontalLineCount(categoryCards,limit),CategoryStripHeight(menu),[&](const RowIds& page,float maxWidth) {
                    bool first=true;
                    for(const auto& entry:menu.categories) if(RowIndex(page,entry.categoryIndex)) {
                        if(!first) ImGui::SameLine();
                        first=false;
                        DrawCategory(entry,selected,std::min(maxWidth,CategoryWidth(entry)));
                    }
                });
            if(const auto* category=ResolveCategory(menu,selected)) {
                cursor.Sync(*category);
                const auto optionCards=MeasureOptionWidths(*category);
                float rowHeight=RowCardHeight(false);
                std::size_t rowCount=1;
                for(const auto& entry:menu.categories) if(Visible(entry)) {
                    rowHeight=std::max(rowHeight,OptionStripHeight(entry));
                    const auto count=&entry==category?HorizontalLineCount(optionCards,limit):
                        HorizontalLineCount(MeasureOptionWidths(entry),limit);
                    rowCount=std::max(rowCount,count);
                }
                HorizontalGrid("attachments","attachments",optionCards,cursor.option,rowCount,rowHeight,[&](const RowIds& page,float maxWidth) {
                        bool first=true;
                        for(const auto& option:category->options) if(RowIndex(page,option.optionIndex)) {
                            if(!first) ImGui::SameLine();
                            first=false;
                            DrawOption(*category,option,cheat,select,&cursor.option,
                                std::min(maxWidth,OptionWidth(*category,option)));
                        }
                    });
            }
        }
        ImGui::PopStyleVar();
    }
}
