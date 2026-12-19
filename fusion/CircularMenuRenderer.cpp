#include "CircularMenuRenderer.h"
#include "CircularMenuGeometry.h"
#include "QuickMenuCard.h"
#include "WheelLabelLayout.h"
#include "AdaptiveMenuGrid.h"
#include <imgui.h>
#include <cfloat>

namespace k2040::fusion_qam {
    namespace {
        struct Item { std::string name,status; bool installed=false, actionable=true; std::string fullName; };
        struct FittedLabel { std::vector<std::string> lines; float size{}; };
        ImVec2 Translate(ImVec2 center, WheelPoint p, float radius) {
            return {center.x+p.x*radius,center.y+p.y*radius};
        }
        float Measure(const std::string& value,float size) {
            return ImGui::GetFont()->CalcTextSizeA(size,FLT_MAX,0,value.c_str()).x;
        }
        std::string Truncate(std::string text,float size,float width) {
            if (Measure(text,size)<=width) return text;
            while (!text.empty()) {
                auto n=text.size()-1;
                while (n && (static_cast<unsigned char>(text[n])&0xc0)==0x80) --n;
                text.resize(n);
                if (Measure(text+"...",size)<=width) return text+"...";
            }
            return "";
        }
        // Whole words, measured at the actual font size. Reduce size before
        // truncating. At most two lines, as in the original wheel renderer.
        FittedLabel Fit(const std::string& text,float width,float height,float base) {
            const float min=std::min(base,std::max(7.0F,base*.67F));
            for (float size=base;size>=min;size-=.5F) {
                if (size<=height && Measure(text,size)<=width) return {{text},size};
                if (2.1F*size>height) continue;
                std::vector<std::string> best;
                float narrow=FLT_MAX;
                for (std::size_t n=1;n+1<text.size();++n) {
                    if (text[n]!=' ') continue;
                    auto a=text.substr(0,n),b=text.substr(n+1);
                    const auto w=std::max(Measure(a,size),Measure(b,size));
                    if (w<=width && w<narrow) {best={a,b};narrow=w;}
                }
                if (!best.empty()) return {best,size};
            }
            return {{Truncate(text,min,width)},min};
        }
        void Label(ImDrawList* dl, ImVec2 point, const FittedLabel& fit, ImU32 color,float rotation=0,std::optional<ImVec2> staging={}) {
            if (fit.lines.empty()) return;
            const auto start=dl->VtxBuffer.Size;
            const auto stage=staging.value_or(point);
            float y=stage.y-fit.lines.size()*fit.size*.5F;
            for (const auto& line:fit.lines) {
                const auto width=Measure(line,fit.size);
                dl->AddText(ImGui::GetFont(),fit.size,{stage.x-width*.5F,y},color,line.c_str());
                y+=fit.size;
            }
            if (rotation!=0||staging) {
                const auto angle=rotation*Pi/180.0F;
                const auto c=std::cos(angle),s=std::sin(angle);
                for (int i=start;i<dl->VtxBuffer.Size;++i) {
                    auto& pos=dl->VtxBuffer[i].pos;
                    const float x=pos.x-stage.x,y=pos.y-stage.y;
                    pos={point.x+c*x-s*y,point.y+s*x+c*y};
                }
            }
        }
        void DrawCurvedLabel(ImDrawList* dl,ImVec2 center,float mid,float angle,
            const FittedLabel& fit,ImU32 ink) {
            const float dir=ArcDirection(angle);
            // Bend every glyph vertex around the annulus. Each line
            // has its own baseline; no straight-text substitution.
            for(std::size_t i=0;i<fit.lines.size();++i) {
                const auto& line=fit.lines[i];
                const float w=Measure(line,fit.size);
                const float localY=(static_cast<float>(i)-(fit.lines.size()-1)*.5F)*fit.size;
                const float r=std::max(1.0F,mid-dir*localY);
                const int start=dl->VtxBuffer.Size;
                dl->AddText(ImGui::GetFont(),fit.size,{center.x-w*.5F,center.y-fit.size*.5F},ink,line.c_str());
                for(int v=start;v<dl->VtxBuffer.Size;++v) {
                    auto& pos=dl->VtxBuffer[v].pos;
                    const auto q=ArcTextPoint(r,angle,dir,pos.x-center.x,pos.y-center.y);
                    pos={center.x+q.x,center.y+q.y};
                }
            }
        }
        bool DrawArcLabel(ImDrawList* dl, ImVec2 center,float radius,const WheelSlice& s,
            const std::string& text,ImU32 ink) {
            if(s.node) return false;
            const float inner=s.inner*radius,outer=s.outer*radius;
            const float mid=(inner+outer)*.5F,thickness=outer-inner;
            const float pad=2*CardUnit();
            const float font=std::min(ImGui::GetFontSize(),thickness*.60F);
            const float width=std::max(1.0F,(mid-thickness*.5F)*(s.sweep-1.0F)*Pi/180.0F-2*pad);
            const auto fit=Fit(text,width,std::max(1.0F,thickness-2*pad),font);
            DrawCurvedLabel(dl,center,mid,s.center,fit,ink);
            return true;
        }
        void SliceShape(ImDrawList* dl, ImVec2 center, float radius, const WheelSlice& s,
            ImU32 color, ImU32 edge) {
            if (s.node) {
                auto p=Translate(center,Polar(s.inner,s.center),radius);
                dl->AddCircleFilled(p,s.outer*radius,color,40);
                dl->AddCircle(p,s.outer*radius,edge,40,1.5F);
                return;
            }
            const auto count=std::max(4,static_cast<int>(std::ceil(s.sweep/3.0F)));
            const float begin=s.center-s.sweep*.5F;
            // Do not outline each tessellation quad: only the sector boundary.
            const auto flags=dl->Flags;
            dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
            for (int i=0;i<count;++i) {
                const float a=begin+s.sweep*i/count,b=begin+s.sweep*(i+1)/count;
                dl->AddQuadFilled(Translate(center,Polar(s.inner,a),radius),Translate(center,Polar(s.outer,a),radius),
                    Translate(center,Polar(s.outer,b),radius),Translate(center,Polar(s.inner,b),radius),color);
            }
            dl->Flags=flags;
            for(int i=0;i<=count;++i) dl->PathLineTo(Translate(center,Polar(s.outer,begin+s.sweep*i/count),radius));
            for(int i=count;i>=0;--i) dl->PathLineTo(Translate(center,Polar(s.inner,begin+s.sweep*i/count),radius));
            dl->PathStroke(edge,ImDrawFlags_Closed,1.0F);
        }
        template<class Lookup>
        void DrawSlices(ImDrawList* dl, ImVec2 center, float radius,
            const std::vector<WheelSlice>& slices, std::optional<std::uint32_t> selected,
            std::optional<std::uint32_t> hovered, Lookup lookup, bool spokes=false, bool diagonal=false, const std::vector<FittedWheelLabel>* measured=nullptr) {
            for (const auto& s:slices) {
                const auto item=lookup(s.id);
                const bool active=selected==s.id;
                const bool highlighted=active||(hovered==s.id&&item.actionable);
                const auto fill=MenuFill(highlighted,item.installed);
                const auto edge=MenuEdge(highlighted,item.installed);
                SliceShape(dl,center,radius,s,fill,edge);
                const float mid=s.node?s.inner:(s.inner+s.outer)*.5F;
                const float safe=s.node?s.outer:
                    std::min((s.outer-s.inner)*.5F,mid*std::sin(std::min(s.sweep*.5F,90.0F)*Pi/180.0F));
                // A conservative inscribed box for upright labels; two
                // lines and font fitting replace the old forced ellipses.
                const float box=std::max(1.0F,safe*radius*1.40F-4);
                const float base=std::min(ImGui::GetFontSize(),radius*.085F);
                const auto point=Translate(center,Polar(mid,s.center),radius);
                const auto ink=MenuInk(highlighted,item.installed,item.actionable);
                if(measured) {
                    if(const auto* label=FindWheelLabel(*measured,s.id)) {
                        if(spokes) Label(dl,point,{label->lines,label->size},ink,ClockLabelRotation(s.center),center);
                        else DrawCurvedLabel(dl,center,mid*radius,s.center,{label->lines,label->size},ink);
                    }
                } else if(diagonal) {
                    const float radialWidth=(s.outer-s.inner)*radius-4*CardUnit();
                    const float tangentHeight=2*s.inner*radius*std::sin(s.sweep*.5F*Pi/180.0F)-3*CardUnit();
                    Label(dl,point,Fit(item.name,std::max(1.0F,radialWidth),std::max(1.0F,tangentHeight),base),
                        ink,DiagonalRotation(s.center));
                } else if(!DrawArcLabel(dl,center,radius,s,item.name,ink)) {
                    Label(dl,point,Fit(item.name,box,box,base),ink);
                }
            }
        }
        const EcoMenuOption* FindOption(const EcoMenuCategory& category,std::uint32_t id) {
            for (const auto& option:category.options)
                if (option.optionIndex==id && Visible(option)) return &option;
            return nullptr;
        }
        Item OptionItem(const EcoMenuCategory& category,std::uint32_t id,bool cheat) {
            if (const auto* option=FindOption(category,id)) {
                return {DisplayOption(category,*option),
                    Installed(*option)?"Installed":!Actionable(*option)?"Unavailable: "+option->status:
                    !cheat && option->hasLooseMod?"Uses 1 loose mod":"Available",
                    Installed(*option),Actionable(*option),option->label.empty()?"Unnamed attachment":option->label};
            }
            return {"Unavailable","Unavailable",false,false,""};
        }
        Item CategoryItem(const EcoWeaponMenu& menu,std::uint32_t id) {
            for (const auto& category:menu.categories)
                if (category.categoryIndex==id && Visible(category))
                    return {category.label.empty()?"Unnamed category":category.label,"",false,true,""};
            return {"Unavailable","",false,false,""};
        }
        void Canvas(Presentation mode,const EcoWeaponMenu& menu,const EcoMenuCategory& category,
            std::optional<std::uint32_t>& selected,HorizontalCursor& cursor,
            bool cheat,float size,bool optionFan,const SelectAttachment& select) {
            if (size<24) return;
            const auto origin=ImGui::GetCursorScreenPos();
            const auto center=ImVec2(origin.x+size*.5F,origin.y+size*.5F);
            const float radius=size*.49F;
            const auto ids=VisibleCategoryIds(menu), optionIds=VisibleOptionIds(category);
            auto categories=CategoryWheel(mode,ids,selected);
            float parentAngle=0;
            for (const auto& c:categories) if (selected==c.id) parentAngle=c.center;
            const WheelPlan emptyPlan;
            const auto& plan=optionFan?CachedWheelPlan(category,radius,mode,parentAngle,cursor.option):emptyPlan;
            const auto& labels=plan.labels;
            const auto& pages=plan.pages;
            const auto page=RadialPageIndex(pages,cursor.option);
            const std::vector<WheelSlice> emptyOptions;
            const auto& options=mode==Presentation::Clock?plan.clock:
                pages.empty()?emptyOptions:pages[page].slices;
            const bool clicked=ImGui::InvisibleButton("wheel",ImVec2(mode==Presentation::Hybrid?size*.74F:size,size));
            const bool hovered=ImGui::IsItemHovered();
            auto mouse=ImGui::GetIO().MousePos;
            WheelPoint p{(mouse.x-center.x)/radius,(mouse.y-center.y)/radius};
            auto hc=hovered?Hit(categories,p):std::nullopt;
            auto ho=hovered?Hit(options,p):std::nullopt;
            const float hub=mode==Presentation::Hybrid?.36F:
                mode==Presentation::Orbit?88.0F/215:
                .21F;
            const bool inHub=hovered && std::hypot(p.x,p.y)<hub;
            const bool pager=mode==Presentation::Radial && pages.size()>1;
            // Native theme colors apply to the actual wheel and nothing else.
            auto* dl=ImGui::GetWindowDrawList();
            dl->PushClipRect(origin,{origin.x+size,origin.y+size},true);
            if (mode==Presentation::Orbit)
                dl->AddCircle(center,radius*.79F,palette.edge,64,1.5F);
            dl->AddCircleFilled(center,radius*hub,palette.panel,64);
            dl->AddCircle(center,radius*hub,palette.edge,64,1.5F);
            DrawSlices(dl,center,radius,categories,selected,hc,[&](auto id){return CategoryItem(menu,id);},false,mode==Presentation::Hybrid);
            DrawSlices(dl,center,radius,options,cursor.option,ho,[&](auto id){return OptionItem(category,id,cheat);},
                mode==Presentation::Clock,false,&labels);
            const auto color=palette.text;
            const float font=std::min(ImGui::GetFontSize(),radius*hub*.38F);
            const float hubRadius=radius*hub;
            const auto labelWidth=hubRadius*1.65F;
            Label(dl,{center.x,center.y-hubRadius*(pager?.52F:.40F)},
                Fit(category.label,hubRadius*1.40F,hubRadius*(pager?.35F:.42F),
                    std::min(font,hubRadius*(pager?.35F:.42F))),color);
            const auto count=std::to_string(optionIds.size())+(optionIds.size()==1?" attachment":" attachments");
            Label(dl,{center.x,center.y+hubRadius*(pager?0.0F:.18F)},
                Fit(count,labelWidth,hubRadius*(pager?.60F:.68F),font*.90F),color);
            if (pager) {
                const auto text="<  "+std::to_string(page+1)+" / "+std::to_string(pages.size())+"  >";
                Label(dl,{center.x,center.y+hubRadius*.55F},
                    Fit(text,hubRadius*1.40F,hubRadius*.30F,std::min(font*.85F,hubRadius*.30F)),color);
            }
            dl->PopClipRect();
            if (hc) {
                const auto item=CategoryItem(menu,*hc);
                ImGui::SetTooltip("%s",item.name.c_str());
            } else if (ho) {
                const auto item=OptionItem(category,*ho,cheat);
                ImGui::SetTooltip("%s%s%s",item.fullName.empty()?item.name.c_str():item.fullName.c_str(),item.status.empty()?"":"\n",item.status.c_str());
            } else if (pager && inHub && p.y>hub*.3F) ImGui::SetTooltip("Previous / next attachment page");
            // Scroll changes the cursor/page only. A deliberate click on an
            // actionable attachment uses the original explicit activation.
            const float scroll=hovered?ImGui::GetIO().MouseWheel:0;
            if (scroll!=0) {
                const int direction=scroll>0?-1:1;
                if (!optionFan || hc || (mode==Presentation::Clock && inHub))
                    StepWrapped(ids,selected,direction);
                else if (mode==Presentation::Radial) StepRadialPage(pages,cursor.option,direction);
                else StepWrapped(optionIds,cursor.option,direction);
            } else if (clicked && hc) selected=hc;
            else if (clicked && ho) {
                cursor.option=ho;
                if (auto* option=FindOption(category,*ho);option && Actionable(*option))
                    select(category.categoryIndex,option->optionIndex);
            } else if (clicked && pager && inHub && p.y>hub*.30F && std::abs(p.x)>hub*.20F)
                StepRadialPage(pages,cursor.option,p.x<0?-1:1);
        }
        void OptionList(Presentation mode,const EcoMenuCategory& category,HorizontalCursor& cursor,
            bool cheat,float widthLimit,float height,const SelectAttachment& select,bool reveal) {
            if(mode==Presentation::Hybrid) {
                const float u=CardUnit(),bar=ImGui::GetStyle().ScrollbarSize;
                const float width=std::max(1.0F,std::min(CategoryListWidth(category),widthLimit-bar-4*u));
                const auto plan=AttachmentColumns(category,width,std::max(1.0F,height-4*u),
                    ColumnCapacity(widthLimit-bar-4*u,width));
                DrawColumnGroup("option-list",plan,widthLimit,height,[&](auto id) {
                    return LabelCardHeight(OptionItem(category,id,cheat).name,width,false);
                },[&](auto id,float w) {
                    const auto item=OptionItem(category,id,cheat);
                    ImGui::PushID(static_cast<int>(id));
                    if(QuickMenuCard("###option",item.name,{w,LabelCardHeight(item.name,w,false)},
                        cursor.option==id,item.installed,item.actionable,false)) {
                        cursor.option=id;select(category.categoryIndex,id);
                    }
                    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                        ImGui::SetTooltip("%s",item.fullName.empty()?item.name.c_str():item.fullName.c_str());
                    ImGui::PopID();
                });
                return;
            }
            const auto ids=VisibleOptionIds(category);
            const bool orbit=mode==Presentation::Orbit;
            const float u=CardUnit();
            float rowHeight=RowCardHeight(false);
            if(orbit) for(auto id:ids) {
                const auto item=OptionItem(category,id,cheat);
                rowHeight=std::max(rowHeight,LabelCardHeight(item.name,std::max(1.0F,widthLimit-OrbitRailBend(widthLimit,u)-4*u),false));
            }
            const auto capacity=RailCapacity(std::max(1.0F,height-4*u),rowHeight);
            const auto window=[&]() {return orbit&&ids.size()>capacity?RailWindow(ids,cursor.option,capacity):ids;};
            auto displayed=window();
            const auto flags=ImGuiWindowFlags_NoBackground|(orbit?ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse:0);
            if (ImGui::BeginChild("option-list",{widthLimit,height},ImGuiChildFlags_None,flags)) {
                if (orbit && ImGui::IsWindowHovered() && !ImGui::IsItemActive()) {
                    auto scroll=ImGui::GetIO().MouseWheel;
                    if (scroll!=0) {
                        StepWrapped(ids,cursor.option,scroll>0?-1:1);
                        displayed=window();
                    }
                }
                const auto origin=ImGui::GetCursorPos();
                const auto width=ImGui::GetContentRegionAvail().x;
                // Keep the whole rail centered, not the current selection.
                // With a short list, changing focus must not move any row.
                const float listMid=(static_cast<float>(displayed.size())-1)*.5F;
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{CardGap(),CardGap()});
                for (std::size_t i=0;i<displayed.size();++i) {
                    const auto id=displayed[i];
                    const auto item=OptionItem(category,id,cheat);
                    ImGui::PushID(static_cast<int>(id));
                    float rowWidth=std::max(1.0F,width-2*u),actualHeight=LabelCardHeight(item.name,rowWidth,false);
                    if (orbit) {
                        const float offset=static_cast<float>(i)-listMid;
                        const auto card=FitOrbitArcCard(width,rowHeight,i,displayed.size(),u);
                        rowWidth=card.width;
                        actualHeight=rowHeight;
                        ImGui::SetCursorPos({origin.x+card.x,origin.y+height*.50F+offset*(rowHeight+CardGap())-actualHeight*.5F});
                    }

                    if (QuickMenuCard("###option",item.name,{rowWidth,actualHeight},cursor.option==id,
                        item.installed,item.actionable,false)) {
                        cursor.option=id;
                        select(category.categoryIndex,id);
                    }
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s%s%s",item.fullName.empty()?item.name.c_str():item.fullName.c_str(),item.status.empty()?"":"\n",item.status.c_str());
                    if (reveal && !orbit && cursor.option==id) ImGui::SetScrollHereY(.5F);

                    ImGui::PopID();
                }
                ImGui::PopStyleVar();
            }
            ImGui::EndChild();
        }
    }
    void DrawCircularMenu(Presentation mode,const EcoWeaponMenu& menu,bool cheat,
        std::optional<std::uint32_t>& selected,HorizontalCursor& cursor,const SelectAttachment& select) {
        ImGui::PushID("circular");
        const auto* category=ResolveCategory(menu,selected);
        if (!category) { ImGui::TextUnformatted("No attachment category is available."); ImGui::PopID(); return; }
        const bool changedCategory=cursor.category!=selected;
        cursor.Sync(*category);
        const bool split=mode==Presentation::Hybrid||mode==Presentation::Orbit;
        const auto available=ImGui::GetContentRegionAvail();
        const float height=std::max(1.0F,available.y);
        const float u=CardUnit();
        SplitAllocation allocation{};
        if(mode==Presentation::Orbit) {
            allocation=AllocateOrbit(MeasureMenu(menu),available);
        } else if(mode==Presentation::Hybrid) {
            const auto metrics=MeasureMenu(menu);
            const float gap=GridGap(),footprint=.74F;
            const float target=std::min(height-4*u,365*menuLayoutScale);
            const float wheel=std::max(1.0F,std::min(target,
                (available.x-std::min(metrics.optionWidth+ImGui::GetStyle().ScrollbarSize+4*u,available.x*.48F)-gap-4*u)/footprint));
            const auto rail=ReserveAttachments(menu,metrics.optionWidth,std::max(1.0F,available.x-wheel*footprint-gap-4*u),height-8*u);
            const float x=std::max(0.0F,(available.x-wheel*footprint-gap-rail.width)*.5F);
            allocation={wheel,rail.width,x,x+wheel*footprint+gap};
        }
        const float size=split?allocation.wheel:std::max(1.0F,std::min(height,available.x));
        if (split) {
            const auto start=ImGui::GetCursorPos();
            ImGui::SetCursorPos({start.x+allocation.wheelX,start.y+(height-size)*.5F});
            Canvas(mode,menu,*category,selected,cursor,cheat,size,false,select);
            const bool changed=changedCategory||cursor.category!=selected;
            category=ResolveCategory(menu,selected);cursor.Sync(*category);
            const float listWidth=allocation.listWidth;
            float listHeight=height;
            if(mode==Presentation::Hybrid) {
                const float cardWidth=std::max(1.0F,std::min(CategoryListWidth(*category),listWidth-4*u-ImGui::GetStyle().ScrollbarSize));
                const auto plan=AttachmentColumns(*category,cardWidth,std::max(1.0F,height-8*u),
                    ColumnCapacity(listWidth-4*u-ImGui::GetStyle().ScrollbarSize,cardWidth));
                listHeight=std::min(height-4*u,std::max(1.0F,plan.contentHeight+4*u));
            }
            ImGui::SetCursorPos({start.x+allocation.listX,start.y+(height-listHeight)*.5F});
            OptionList(mode,*category,cursor,cheat,listWidth,listHeight,select,changed);
        } else {
            // The complete wheel is the menu. No title, outer frame,
            // separate navigation bars, footer or generic Apply button.
            ImGui::SetCursorPosX(ImGui::GetCursorPosX()+std::max(0.0F,(available.x-size)*.5F));
            ImGui::SetCursorPosY(ImGui::GetCursorPosY()+std::max(0.0F,(height-size)*.5F));
            Canvas(mode,menu,*category,selected,cursor,cheat,size,true,select);
            category=ResolveCategory(menu,selected);cursor.Sync(*category);
        }
        ImGui::PopID();
    }
}
