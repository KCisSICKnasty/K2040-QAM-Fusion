// Headless interaction test against pinned ImGui 1.92.7 (MIT).
// Build with IMGUI_ENABLE_TEST_ENGINE and the four upstream ImGui
// implementation files. No game, renderer backend or OS input is used.
#include "QuickMenuRenderer.h"
#include "CircularMenuGeometry.h"
#include "QuickMenuSurface.h"
#include "WheelLabelLayout.h"
#include <imgui_internal.h>
#include <cassert>
#include <map>
#include <set>
#include <utility>
using namespace k2040;
using namespace k2040::fusion_qam;

static std::map<ImGuiID, ImRect> bounds;
void ImGuiTestEngineHook_ItemAdd(ImGuiContext*, ImGuiID id, const ImRect& bb, const ImGuiLastItemData*) {
    if (id) bounds[id] = bb;
}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext*, ImGuiID, const char*, ImGuiItemStatusFlags) {}
void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}
const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return ""; }

int main() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = {1280,720};
    io.DeltaTime = 1.0F/60.0F;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    assert(pixels && width > 0 && height > 0);
    ImGui::GetCurrentContext()->TestEngineHookItems = true;

    EcoMenuCategory a;
    a.categoryIndex = 12; a.label = "Sights"; a.hasVisibleOptions = true;
    EcoMenuOption first;
    first.optionIndex = 11; first.label = "Standard";
    first.isSelectable = first.isStructurallyValid = true; first.isInstalled = true;
    auto second = first;
    second.optionIndex = 25; second.label = "Reflex"; second.isInstalled = false;
    a.options = {first, second};
    auto b = a;
    b.categoryIndex = 48; b.label = "Receiver";
    b.options[0].optionIndex = 101; b.options[1].optionIndex = 203;
    b.options[1].label = "Light";
    auto blocked = b.options[1];
    blocked.optionIndex = 309; blocked.label = "Unavailable"; blocked.isSelectable = false;
    b.options.push_back(blocked);
    EcoWeaponMenu menu; menu.categories = {a,b};
    HorizontalCursor cursor;
    std::optional<std::uint32_t> category;
    std::vector<std::pair<std::uint32_t,std::uint32_t>> applied;
    bool enabled = true;
    float panelWidth = 1000.0F, panelHeight = 400.0F;
    auto mode=Presentation::Horizontal;
    ImGuiID wheel{}, nextPage{};
    ImGuiID categoryRow{}, optionRow{};
    ImGuiID nextCategory{}, previousCategory{}, nextOption{}, previousOption{}, apply{};
    auto frame = [&] {
        bounds.clear();
        ImGui::NewFrame();
        SetMenuPalette({IM_COL32(10,20,30,225),IM_COL32(30,40,50,255),
            IM_COL32(230,240,250,255),IM_COL32(130,140,150,255),IM_COL32(80,180,240,255),
            IM_COL32(80,180,240,255),IM_COL32(10,20,30,255),
            IM_COL32(100,220,130,255),IM_COL32(20,65,35,225)});
        assert(MenuInk(true,true,false)==palette.installed);
        assert(MenuFill(false,true)==palette.installedFill);
        assert(MenuInk(true,false,true)==palette.selectionText);
        const auto transparent=ResolveOpacity(palette,0,1.0F);
        for(auto c:{transparent.panel,transparent.selection,transparent.installedFill}) assert((c&IM_COL32_A_MASK)==0);
        for(auto c:{transparent.edge,transparent.text,transparent.accent,transparent.installed}) assert((c&IM_COL32_A_MASK)==IM_COL32_A_MASK);
        const auto dim=ResolveOpacity(palette,.5F,.25F);
        assert((dim.panel>>IM_COL32_A_SHIFT)==128&&(dim.text>>IM_COL32_A_SHIFT)==64);
        const auto inherited=ResolveOpacity(palette,.1F,std::nullopt);
        assert(inherited.text==palette.text&&inherited.edge==palette.edge);
        assert((inherited.selection>>IM_COL32_A_SHIFT)==26);
        ImGui::SetNextWindowPos({30,30}, ImGuiCond_Always);
        ImGui::SetNextWindowSize({panelWidth,panelHeight}, ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0);
        BeginSurfaceStyle();
        ImGui::Begin("QAM test", nullptr, kQuickMenuSurfaceFlags);
        auto* surface=ImGui::GetCurrentWindow();
        assert((surface->Flags & kQuickMenuSurfaceFlags)==kQuickMenuSurfaceFlags);
        assert(surface->TitleBarHeight==0.0F && surface->WindowBorderSize==0.0F);
        ImGui::PushID("categories");
        nextCategory = ImGui::GetID("###next");
        previousCategory = ImGui::GetID("###previous");
        categoryRow = ImGui::GetID("row");
        ImGui::PopID();
        ImGui::PushID("attachments");
        nextOption = ImGui::GetID("###next");
        previousOption = ImGui::GetID("###previous");
        optionRow = ImGui::GetID("row");
        ImGui::PopID();
        apply = ImGui::GetID("###Apply selected");
        if (mode!=Presentation::Horizontal) {
            ImGui::PushID("circular");
            wheel=ImGui::GetID("wheel");
            apply=ImGui::GetID("###Apply selected");
            ImGui::PushID("Category"); nextCategory=ImGui::GetID("###next"); previousCategory=ImGui::GetID("###previous"); ImGui::PopID();
            ImGui::PushID("Attachment"); nextOption=ImGui::GetID("###next"); previousOption=ImGui::GetID("###previous"); ImGui::PopID();
            ImGui::PushID("Page"); nextPage=ImGui::GetID("###next"); ImGui::PopID();
            ImGui::PopID();
        }
        ImGui::BeginDisabled(!enabled);
        DrawQuickMenuLayout(mode, menu, true, category, cursor,
            [&](auto cat, auto opt) { applied.emplace_back(cat,opt); });
        ImGui::EndDisabled();
        ImGui::End();
        EndSurfaceStyle();
        ImGui::Render();
    };
    auto clickPoint = [&](ImVec2 center) {
        io.AddMousePosEvent(center.x,center.y); frame();
        io.AddMouseButtonEvent(0,true); frame();
        io.AddMouseButtonEvent(0,false); frame();
        io.AddMousePosEvent(5,5); frame();
    };
    auto click = [&](ImGuiID id) {
        assert(bounds.count(id)); clickPoint(bounds.at(id).GetCenter());
    };
    frame(); frame();
    int rows = 0;
    for (const auto* window : ImGui::GetCurrentContext()->Windows) {
        if (window->Active && window->ParentWindow && (window->Flags & ImGuiWindowFlags_ChildWindow) &&
            (window->ChildId==categoryRow||window->ChildId==optionRow)) {
            ++rows; assert(window->ScrollMax.x == 0.0F);
        }
    }
    assert(rows == 2);
    assert(category == 12 && cursor.option == 11);
    assert(!bounds.count(nextCategory) && !bounds.count(previousCategory));
    assert(!bounds.count(nextOption) && !bounds.count(previousOption));
    // When all labels fit, arrows and scrollbar tracks are unnecessary.
    // Use real card IDs to confirm short-row selection and activation.
    auto findCard=[&](ImGuiID row,std::initializer_list<unsigned> ids,const char* label) {
        for(auto* window:ImGui::GetCurrentContext()->Windows) {
            if(!window->Active || window->ChildId!=row) continue;
            auto seed=window->IDStack[0];
            for(auto id:ids) seed=ImHashData(&id,sizeof(id),seed);
            return ImHashStr(label,0,seed);
        }
        return ImGuiID{};
    };
    click(findCard(categoryRow,{48},"###category"));
    assert(category==48 && cursor.option==101 && applied.empty());
    click(findCard(optionRow,{48,309},"###option"));
    assert(applied.empty());
    click(findCard(optionRow,{48,203},"###option"));
    assert(applied.size()==1 && applied[0].first==48 && applied[0].second==203);
    enabled=false;frame();
    click(findCard(categoryRow,{12},"###category"));assert(category==48);
    enabled=true;frame();
    click(findCard(categoryRow,{12},"###category"));assert(category==12 && cursor.option==11);
    // Also verify that stepping to items beyond the viewport moves the
    // real ImGui child scroll position, without applying anything.
    panelWidth = 160;
    menu.categories[0].label = "Long primary sight category";
    menu.categories[1].label = "Long secondary receiver category";
    menu.categories[1].options[0].label = "Long standard receiver";
    menu.categories[1].options[1].label = "Long improved receiver";
    menu.categories[1].options[2].label = "Long unavailable receiver";
    frame(); frame();
    auto rowWindow = [&](ImGuiID id) -> ImGuiWindow* {
        for (auto* window : ImGui::GetCurrentContext()->Windows)
            if ((window->Flags & ImGuiWindowFlags_ChildWindow) && window->ChildId == id)
                return window;
        return nullptr;
    };
    const auto fullCard=[&](ImGuiID row,ImGuiID id) {
        assert(id&&bounds.count(id));
        const auto* child=rowWindow(row);
        const auto rect=bounds.at(id);
        assert(child&&rect.Min.x>=child->Pos.x-1&&rect.Max.x<=child->Pos.x+child->Size.x+1);
        assert(rect.Min.y>=child->Pos.y-1&&rect.Max.y<=child->Pos.y+child->Size.y+1);
    };
    // Two category rows and three attachment rows fit without navigation.
    assert(!bounds.count(nextCategory)&&!bounds.count(previousCategory));
    fullCard(categoryRow,findCard(categoryRow,{12},"###category"));
    click(findCard(categoryRow,{48},"###category"));
    assert(category==48 && cursor.option==101 && applied.size()==1);
    fullCard(categoryRow,findCard(categoryRow,{48},"###category"));
    assert(!bounds.count(nextOption)&&!bounds.count(previousOption));
    assert(!bounds.count(apply));
    for(auto id:{101u,203u,309u}) fullCard(optionRow,findCard(optionRow,{48,id},"###option"));
    const auto firstRow=bounds.at(findCard(optionRow,{48,101},"###option"));
    const auto lastRow=bounds.at(findCard(optionRow,{48,309},"###option"));
    assert(lastRow.Min.y>firstRow.Min.y);
    // A genuinely oversized strip needs one pair of page arrows.
    const auto savedOptions=menu.categories[1].options;
    for(unsigned n=0;n<6;++n) {
        auto o=second;o.optionIndex=600+n;o.label="Additional very long attachment "+std::to_string(n);
        menu.categories[1].options.push_back(o);
    }
    frame();frame();
    assert(bounds.count(nextOption)&&bounds.count(previousOption));
    click(nextOption);
    assert(cursor.option==600&&applied.size()==1);
    fullCard(optionRow,findCard(optionRow,{48,600},"###option"));
    click(previousOption);
    assert(cursor.option==101&&applied.size()==1);
    menu.categories[1].options=savedOptions;
    panelWidth=1000; panelHeight=670;
    auto scrollPoint=[&](ImVec2 point,float delta) {
        io.AddMousePosEvent(point.x,point.y);frame();
        io.AddMouseWheelEvent(0,delta);frame();frame();
        io.AddMousePosEvent(5,5);frame();
    };
    auto wheelPoint=[&](const WheelSlice& s) {
        auto box=bounds.at(wheel);
        auto center=ImVec2(box.Min.x+box.GetHeight()*.5F,box.Min.y+box.GetHeight()*.5F); auto radius=box.GetHeight()*.49F;
        auto p=Polar(s.node?s.inner:(s.inner+s.outer)*.5F,s.center);
        return ImVec2(center.x+p.x*radius,center.y+p.y*radius);
    };
    auto optionID=[&](unsigned id) -> ImGuiID {
        for(auto* w:ImGui::GetCurrentContext()->Windows) {
            if (!(w->Flags&ImGuiWindowFlags_ChildWindow) || !w->Active) continue;
            const auto seed=ImHashData(&id,sizeof(id),w->IDStack[0]);
            const auto key=ImHashStr("###option",0,seed);
            if(bounds.count(key)) return key;
        }
        return 0;
    };
    for (auto presentation:{Presentation::Radial,Presentation::Hybrid,Presentation::Orbit,Presentation::Clock}) {
        mode=presentation; category.reset(); cursor={}; applied.clear();
        frame(); frame();
        assert(category==12 && cursor.option==11);
        assert(bounds.count(wheel));
        const auto initialWheel=bounds.at(wheel);
        auto target=CategoryWheel(mode,VisibleCategoryIds(menu),category)[1];
        clickPoint(wheelPoint(target));
        assert(category==48 && cursor.option==101 && applied.empty());
        const auto changedWheel=bounds.at(wheel);
        assert(initialWheel.Min.x==changedWheel.Min.x && initialWheel.Min.y==changedWheel.Min.y);
        assert(initialWheel.Max.x==changedWheel.Max.x && initialWheel.Max.y==changedWheel.Max.y);
        auto cats=CategoryWheel(mode,VisibleCategoryIds(menu),category);
        float parent=0;
        for(auto c:cats) if(c.id==48) parent=c.center;
        if(mode==Presentation::Radial) {
            auto pages=MeasuredRadialPages(menu.categories[1],bounds.at(wheel).GetHeight()*.49F,parent);
            auto choices=pages[RadialPageIndex(pages,cursor.option)].slices;
            for(auto c:choices) if(c.id==309) clickPoint(wheelPoint(c));
            assert(applied.empty());
            for(auto c:choices) if(c.id==203) clickPoint(wheelPoint(c));
        } else if(mode==Presentation::Clock) {
            const auto radius=bounds.at(wheel).GetHeight()*.49F;
            auto choices=MeasuredClockLayout(menu.categories[1],radius,cursor.option,parent);
            scrollPoint(wheelPoint(choices.front()),-1);
            assert(cursor.option==203 && applied.empty());
            choices=MeasuredClockLayout(menu.categories[1],radius,cursor.option,parent);
            assert(choices.front().id==203);
            clickPoint(wheelPoint(choices.front()));
        } else {
            auto id=optionID(203); assert(id);
            click(id);
        }
        assert(applied.size()==1 && applied[0].first==48 && applied[0].second==203);
        enabled=false;frame();
        clickPoint(wheelPoint(CategoryWheel(mode,VisibleCategoryIds(menu),category)[0]));
        assert(category==48 && applied.size()==1);
        enabled=true;frame();
        clickPoint(wheelPoint(CategoryWheel(mode,VisibleCategoryIds(menu),category)[0]));
        assert(category==12 && cursor.option==11);
    }
    // Radial mouse wheel and integrated page control traverse partial pages
    // without generating a gameplay request.
    mode=Presentation::Radial; category=48; cursor={}; applied.clear();
    auto& receiver=menu.categories[1];
    for(unsigned i=0;i<13;++i) {
        auto extra=second; extra.optionIndex=400+i*3; extra.label="Long custom attachment "+std::to_string(i);
        receiver.options.push_back(extra);
    }
    frame();frame();
    auto box=bounds.at(wheel);
    auto point=box.GetCenter();
    float radialParent=0;
    for(auto slice:CategoryWheel(mode,VisibleCategoryIds(menu),category))
        if(slice.id==category) radialParent=slice.center;
    auto pages=MeasuredRadialPages(receiver,box.GetWidth()*.49F,radialParent);
    const auto start=RadialPageIndex(pages,cursor.option);
    for(std::size_t n=1;n<=pages.size();++n) {
        scrollPoint(point,-1);
        assert(RadialPageIndex(pages,cursor.option)==(start+n)%pages.size() && applied.empty());
    }
    const float radius=box.GetWidth()*.49F;
    if(pages.size()>1) {
        clickPoint({point.x+radius*.12F,point.y+radius*.14F});
        assert(RadialPageIndex(pages,cursor.option)==(start+1)%pages.size() && applied.empty());
    }

    // A long receiver list must not shift the category controls; split
    // layouts use extra height rather than constraining the rail to the wheel.
    auto childNamed=[&](const char* name)->ImGuiWindow* {
        for(auto* w:ImGui::GetCurrentContext()->Windows)
            if(w->Active && (w->Flags&ImGuiWindowFlags_ChildWindow) &&
                std::string_view(w->Name).find(name)!=std::string_view::npos) return w;
        return nullptr;
    };
    const auto near=[](float a,float b){return std::abs(a-b)<2.0F;};
    mode=Presentation::Cascade; category=12; cursor={}; frame();frame();
    auto* left=childNamed("/categories");
    auto* right=childNamed("/attachments");
    assert(left&&right);
    const auto leftPos=left->Pos,leftSize=left->Size;
    const auto rightX=right->Pos.x;
    const float centerY=30+panelHeight*.5F;
    assert(near(leftPos.y+leftSize.y*.5F,centerY));
    assert(near(right->Pos.y+right->Size.y*.5F,centerY));
    assert(right->ScrollMax.y==0&&!right->ScrollbarY);
    const auto switchCategory=ImHashStr("###category",0,ImHashData(&receiver.categoryIndex,sizeof(receiver.categoryIndex),left->IDStack[0]));
    click(switchCategory);
    assert(category==48);
    left=childNamed("/categories");right=childNamed("/attachments");
    assert(left&&right);
    assert(near(left->Pos.x,leftPos.x)&&near(left->Pos.y,leftPos.y)&&near(left->Size.y,leftSize.y));
    assert(near(right->Pos.x,rightX)&&near(right->Pos.y+right->Size.y*.5F,centerY));
    assert(right->Size.y>left->Size.y);
    // Large and small list: the wheel and right-hand column stay at
    // fixed screen coordinates; count actual rendered attachment cards.
    for(auto p:{Presentation::Hybrid,Presentation::Orbit}) {
        mode=p; category=12; cursor={};frame();frame();
        const auto oldWheel=bounds.at(wheel);
        auto* list=childNamed("/option-list");
        assert(list);
        const auto listX=list->Pos.x;
        const auto initialListHeight=list->Size.y;
        auto target=CategoryWheel(mode,VisibleCategoryIds(menu),category)[1];
        clickPoint(wheelPoint(target));
        assert(category==48);
        const auto newWheel=bounds.at(wheel);
        assert(oldWheel.Min.x==newWheel.Min.x&&oldWheel.Min.y==newWheel.Min.y);
        assert(oldWheel.Max.x==newWheel.Max.x&&oldWheel.Max.y==newWheel.Max.y);
        list=childNamed("/option-list");
        assert(list&&near(list->Pos.x,listX));
        if(p==Presentation::Orbit) {
            unsigned shown=0;
            for(auto& o:receiver.options) {
                auto id=optionID(o.optionIndex);
                if(id) {
                    const auto rect=bounds.at(id);
                    assert(rect.Min.y>=list->Pos.y-1 && rect.Max.y<=list->Pos.y+list->Size.y+1);
                    ++shown;
                }
            }
            assert(shown==receiver.options.size());
            const auto order=VisibleOptionIds(receiver);
            const auto first=bounds.at(optionID(order.front()));
            const auto middle=bounds.at(optionID(order[order.size()/2]));
            const auto last=bounds.at(optionID(order.back()));
            assert(middle.Min.x-first.Min.x>10&&std::abs(first.Min.x-last.Min.x)<=1);
        } else {
            assert(list->Size.y>initialListHeight);
            assert(list->ScrollMax.y<=2.0F);
            for(auto& o:receiver.options) {
                auto id=optionID(o.optionIndex);
                assert(id);
                const auto rect=bounds.at(id);
                assert(rect.Min.y>=list->Pos.y-2 && rect.Max.y<=list->Pos.y+list->Size.y+2);
            }
        }
    }
    // Force 16 attachments into two or three columns with a smaller
    // height budget. Every attachment remains visible, and the wheel
    // and category controls remain fixed.
    panelWidth=1050;panelHeight=205;
    for(auto p:{Presentation::Cascade,Presentation::Hybrid}) {
        mode=p;category=48;cursor={};frame();frame();
        auto* list=childNamed(p==Presentation::Cascade?"/attachments":"/option-list");
        assert(list);
        std::set<int> xs;
        for(auto& o:receiver.options) {
            ImGuiID id{};
            if(p==Presentation::Hybrid) id=optionID(o.optionIndex);
            else {
                const auto seed=ImHashData(&receiver.categoryIndex,sizeof(receiver.categoryIndex),list->IDStack[0]);
                id=ImHashStr("###option",0,ImHashData(&o.optionIndex,sizeof(o.optionIndex),seed));
            }
            assert(bounds.count(id));
            const auto rect=bounds.at(id);
            xs.insert(static_cast<int>(std::round(rect.Min.x)));
            assert(rect.Min.x>=list->Pos.x-1&&rect.Max.x<=list->Pos.x+list->Size.x+1);
            assert(rect.Min.y>=list->Pos.y-1&&rect.Max.y<=list->Pos.y+list->Size.y+1);
        }
        assert(xs.size()>=2&&xs.size()<=3&&!list->ScrollbarY);
    }
    panelWidth=1000;panelHeight=670;
    // Exact sizing and transparent no-decoration contract for every mode.
    for (auto p:{Presentation::Cascade,Presentation::Horizontal,Presentation::Hybrid,
            Presentation::Orbit,Presentation::Radial,Presentation::Clock}) {
        auto size=SurfaceSize(p,2,{1280,720},14);
        assert(size.x<=1280*.94F+.01F && size.y<=720*.91F+.01F);
        if(p==Presentation::Radial||p==Presentation::Clock) assert(size.x==size.y);
    }
    // Use the receiver/barrel names from the owner's reported layouts.
    EcoMenuCategory barrel=menu.categories[0], fullReceiver=menu.categories[1];
    barrel.label="Barrel"; barrel.options.clear();
    fullReceiver.label="Receiver"; fullReceiver.options.clear();
    unsigned testId=5000;
    for(const char* label:{"Long Light Ported","Long","Long Ported","Long Light","Short"}) {
        auto opt=second;opt.optionIndex=testId++;opt.label=label;barrel.options.push_back(opt);
    }
    for(const char* label:{"Hardened Piercing Auto","Calibrated Powerful","Powerful Automatic","Rapid Automatic",
        "Hardened Automatic","Armor Piercing Automatic","Powerful","Hardened","Advanced","Calibrated",
        "Heavy Frame","Light Frame","Hair Trigger","Automatic","Standard"}) {
        auto opt=second;opt.optionIndex=testId++;opt.label=label;fullReceiver.options.push_back(opt);
    }
    // Actual font measurement requires an active ImGui frame.
    ImGui::NewFrame();
    ImGui::Begin("measurement");
    for(float density:{.75F,1.0F,1.5F}) {
        densityFactor=density;
        for(float rad:{180.0F,240.0F,320.0F}) {
            const auto validate=[&](const std::vector<WheelSlice>& slices,
                const std::vector<FittedWheelLabel>& labels,bool clock) {
                for(const auto& slice:slices) {
                    const auto* label=FindWheelLabel(labels,slice.id);
                    assert(label&&!label->lines.empty()&&!label->lines.front().empty());
                    const float mid=rad*(slice.inner+slice.outer)*.5F;
                    const auto b=clock?MeasureLabelBounds(mid,slice.center,ClockLabelRotation(slice.center),label->box):ArcLabelBounds(*label,mid);
                    assert(b.minRadius>=rad*slice.inner-.01F);
                    assert(b.maxRadius<=rad*slice.outer+.01F);
                    assert(b.halfSweep<=slice.sweep*.5F+.01F);
                    if(!clock) {
                        const float dir=ArcDirection(slice.center);
                        const float margin=(label->box.height-label->lines.size()*label->size)*.5F;
                        for(std::size_t j=0;j<label->lines.size();++j) {
                            const float r=mid-dir*(static_cast<float>(j)-(label->lines.size()-1)*.5F)*label->size;
                            const float w=WheelTextWidth(label->lines[j],label->size)*.5F+margin;
                            const float h=label->size*.5F+margin;
                            for(float x:{-w,w}) for(float y:{-h,h}) {
                                const auto pt=ArcTextPoint(r,slice.center,dir,x,y);
                                const float rr=std::hypot(pt.x,pt.y);
                                assert(rr>=rad*slice.inner-.01F&&rr<=rad*slice.outer+.01F);
                                assert(AngularDistance(std::atan2(pt.y,pt.x)*180.0F/Pi,slice.center)<=slice.sweep*.5F+.01F);
                            }
                        }
                    }
                    assert(Hit(slices,Polar((slice.inner+slice.outer)*.5F,slice.center))==slice.id);
                    for(auto other:slices) if(other.id!=slice.id)
                        assert(AngularDistance(slice.center,other.center)>=(slice.sweep+other.sweep)*.5F-.01F);
                }
            };
            for(float anchor:{-135.0F,-90.0F,-45.0F,0.0F,45.0F,90.0F,135.0F,180.0F}) {
                auto shortLabels=MeasureWheelLabels(barrel,rad,Presentation::Clock);
                auto shortWheel=ClockLayout(shortLabels,rad,barrel.options[2].optionIndex,anchor);
                assert(shortWheel.size()==barrel.options.size());
                assert(shortWheel.front().outer<.94F);
                validate(shortWheel,shortLabels,true);
                auto longLabels=MeasureWheelLabels(fullReceiver,rad,Presentation::Clock);
                auto longWheel=ClockLayout(longLabels,rad,fullReceiver.options[10].optionIndex,anchor);
                // At the normal Clock size, all 15 must fit at the active
                // font size. On a deliberately tiny wheel, retain readable
                // text and verify every option is still reachable by scrolling.
                assert(longWheel.size()>=11);
                if(rad>=240) assert(longWheel.size()==fullReceiver.options.size());
                else for(const auto& label:longLabels) {
                    auto reachable=ClockLayout(longLabels,rad,label.id,anchor);
                    assert(!reachable.empty()&&reachable.front().id==label.id);
                    validate(reachable,longLabels,true);
                }
                validate(longWheel,longLabels,true);
                if(rad>=240) assert(shortWheel.front().outer<=longWheel.front().outer);
                auto radialLabels=MeasureWheelLabels(fullReceiver,rad,Presentation::Radial);
                auto radialPages=RadialPages(radialLabels,rad,anchor);
                std::set<unsigned> shown;
                for(auto& page:radialPages) {
                    validate(page.slices,radialLabels,false);
                    for(auto id:page.ids) assert(shown.insert(id).second);
                }
                assert(shown.size()==fullReceiver.options.size());
                float budget=0;
                for(const auto& l:radialLabels)
                    budget+=std::max(8.0F,2*ArcLabelBounds(l,rad*.645F).halfSweep+1)+.85F;
                if(budget<=359) assert(radialPages.size()==1);
                if(rad>=320) assert(radialPages.size()==1);
                if(rad>=240&&density==.75F) assert(radialPages.front().ids.size()>=12);
                if(radialPages.size()>1) assert(budget>359);
                for(std::size_t j=0;j+1<radialPages.size();++j) {
                    const auto& pg=radialPages[j];
                    float used=0;for(auto slice:pg.slices) used+=slice.sweep+.35F;
                    const auto* next=FindWheelLabel(radialLabels,radialPages[j+1].ids.front());
                    const float need=std::max(8.0F,2*ArcLabelBounds(*next,rad*.645F).halfSweep+1);
                    assert(used+need+1.5F>359);
                }
            }
        }
    }
    densityFactor=.75F;
    const auto& firstPlan=CachedWheelPlan(fullReceiver,320,Presentation::Radial,90,fullReceiver.options[0].optionIndex);
    assert(firstPlan.pages.size()==1);
    const auto* firstData=firstPlan.pages.front().slices.data();
    const auto& samePlan=CachedWheelPlan(fullReceiver,320,Presentation::Radial,90,fullReceiver.options[1].optionIndex);
    assert(firstData==samePlan.pages.front().slices.data());
    const auto& clockPlan=CachedWheelPlan(fullReceiver,320,Presentation::Clock,90,fullReceiver.options[0].optionIndex);
    assert(clockPlan.clock.front().id==fullReceiver.options[0].optionIndex);
    const auto& rotatedPlan=CachedWheelPlan(fullReceiver,320,Presentation::Clock,90,fullReceiver.options[1].optionIndex);
    assert(rotatedPlan.clock.front().id==fullReceiver.options[1].optionIndex);
    // Use the real surface sizing path at fractional font scale, where
    // rounding previously caused a redundant Cascade scrollbar.
    for(float scale:{.83F,1.0F,1.17F}) {
        ImGui::PushFont(ImGui::GetFont(),13*scale);
        const auto size=SurfaceSize(Presentation::Cascade,scale,{1920,1080},16,&menu);
        const auto metrics=MeasureMenu(menu);
        assert(size.y>0&&size.x>=metrics.optionWidth);
        ImGui::PopFont();
    }
    densityFactor=.75F;
    const auto production=SurfaceSize(Presentation::Cascade,1,{1280,720},16,&menu);
    ImGui::End();ImGui::Render();
    panelWidth=production.x;panelHeight=production.y;mode=Presentation::Cascade;
    category=48;cursor={};frame();frame();
    right=childNamed("/attachments");
    assert(right&&!right->ScrollbarY&&right->ScrollMax.y<=1.0F);
    ImGui::DestroyContext();
}
