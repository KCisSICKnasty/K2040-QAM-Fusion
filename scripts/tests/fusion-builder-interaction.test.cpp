// Headless test of the actual Fusion Builder with a synthetic task/backend.
// Compile with -fno-access-control, pinned Fusion 1.4 headers and ImGui 1.92.7.
// No game data, OS input or F4SE engine calls.
#include "../../fusion/FusionBuilder.cpp"
#include <imgui_internal.h>
#include <cassert>
#include <cstdio>
#include <utility>
#include <vector>

using namespace k2040;
using namespace k2040::fusion_qam;
static std::vector<std::function<void()>> tasks;
static bool throwPost=false;
static unsigned posts=0;
static EcoWeaponMenu model;
static UserSettingsDiagnostics diagnostics;
static bool ready=true, registered=true, saveWorks=true, throwRead=false;
static unsigned reads=0, saves=0, reloads=0, edits=0;
namespace fusionui {
    void QueueGameTask(std::function<void()> fn) { ++posts;if(throwPost)throw 1;tasks.push_back(std::move(fn)); }
    bool SettingsMatches(std::string_view,std::string_view) { return true; }
}
namespace k2040 {
    void FusionQamBridge::Draw(const fusionui::FrameContext&) {}
    void FusionQamBridge::OnFocusChanged(bool) {}
    void FusionQamBridge::SettingsClient::Draw(const fusionui::FrameContext&) {}
    void FusionQamBridge::SettingsClient::OnFocusChanged(bool) {}
    bool FusionQamBridge::ValidateReadyGame(std::uint64_t) { return ready; }
    void FusionQamBridge::SyncSettings() {}
    EquippedWeaponInfo GetEquippedWeaponInfo() {
        ++reads; if(throwRead)throw 1; EquippedWeaponInfo w; w.hasWeapon=model.weapon.formId!=0;w.weapon=model.weapon;return w;
    }
    EcoWeaponMenu BuildEcoWeaponMenu_ReadOnly(const EquippedWeaponInfo&,bool,bool) { return model; }
    void ApplyVisibilityPreferences(EcoWeaponMenu&) {}
    const UserSettingsDiagnostics& GetUserSettingsDiagnostics() {return diagnostics;}
    bool RegisterOrUpdateWeapon(const EcoWeaponMenu&) {return false;}
    bool IsWeaponRegistered(const FormRef&) {return registered;}
    bool SaveUserPreferences(){++saves;if(saveWorks)diagnostics.dirty=false;return saveWorks;}
    void LoadUserPreferences(){++reloads;diagnostics.dirty=false;}
    void ValidateUserPreferencesAgainstLoadedForms(){}
    AuthoredMenuOverride GetAuthoredMenuOverride(const FormRef&) {return AuthoredMenuOverride::Inherit;}
    BracketedTextOverride GetBracketedTextOverride(const FormRef&) {return BracketedTextOverride::Inherit;}
    bool GetForceUnsafeSwaps(const FormRef&) {return false;}
    WeaponMenuProfileCatalog FindWeaponMenuProfiles(const FormRef&) {return {};}
    bool IsCategoryHidden(const FormRef&,const EcoMenuCategory&) {return false;}
    bool IsOptionHidden(const FormRef&,const FormRef&) {return false;}
    bool SetWeaponHidden(const FormRef&,bool){return false;}
    bool SetCategoryHidden(const FormRef&,const EcoMenuCategory&,bool){return false;}
    bool SetOptionHidden(const FormRef&,const FormRef&,bool){return false;}
    bool ResetWeaponVisibility(const FormRef&){return false;}
    bool ResetWeaponOrder(const FormRef&){return false;}
    bool ResetWeaponLabels(const FormRef&){return false;}
    bool SaveMenuOrder(const EcoWeaponMenu&){return false;}
    bool SetCategoryLabel(const FormRef&,const EcoMenuCategory&,const std::string&){return false;}
    bool SetOptionLabel(const FormRef&,const EcoMenuOption&,const std::string&){return false;}
    bool SetAuthoredMenuOverride(const FormRef&,AuthoredMenuOverride){return false;}
    bool SetBracketedTextOverride(const FormRef&,BracketedTextOverride){return false;}
    bool SetForceUnsafeSwaps(const FormRef&,bool){return false;}
    WeaponMenuProfileResult ExportWeaponMenuProfile(const EcoWeaponMenu&){return {};}
#ifdef K2040_QAM_FUSION
    WeaponMenuProfileResult ImportWeaponMenuProfile(const EcoWeaponMenu&,std::string_view){return {};}
#else
    WeaponMenuProfileResult ImportWeaponMenuProfile(const EcoWeaponMenu&,std::size_t){return {};}
#endif
}
static FormRef Form(unsigned id) {
    FormRef f;f.formId=id;f.persistentKey="Test.esm:"+std::to_string(id);f.persistentIdentityValid=true;
    f.displayName="Synthetic weapon";return f;
}
static void Drain() {
    assert(tasks.size()==1);
    auto task=std::move(tasks.front());tasks.clear();task();
}

#ifdef IMGUI_ENABLE_TEST_ENGINE
struct BuilderItem {
    ImGuiID id{};
    std::string window,label;
    ImRect bounds;
};
static std::vector<BuilderItem> builderItems;
static bool captureBuilder=false;
void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& rect, const ImGuiLastItemData*) {
    if(captureBuilder&&id) builderItems.push_back({id,ctx->CurrentWindow->Name,"",rect});
}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext*, ImGuiID id, const char* label, ImGuiItemStatusFlags) {
    if(!captureBuilder) return;
    auto item=std::find_if(builderItems.rbegin(),builderItems.rend(),[&](const auto& entry){return entry.id==id;});
    if(item!=builderItems.rend()) item->label=label;
}
void ImGuiTestEngineHook_Log(ImGuiContext*,const char*,...) {}
const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) {return "";}

static void CheckCompactBuilder() {
    FusionQamBridge owner;
    auto& builder=owner.builderSettings_;
    assert(owner.state_.allowGame(0));
    assert(owner.state_.settingsFocus(true,Lifecycle::SettingsPage::Builder));
    const auto ticket=owner.state_.settings;
    diagnostics={};diagnostics.saveAllowed=true;
    model={};model.valid=true;model.weapon=Form(100);
    for(unsigned i=0;i<5;++i) {
        EcoMenuCategory cat;
        cat.categoryIndex=i+1;cat.persistenceIdentity=Form(200+i);
        cat.label="Category "+std::to_string(i+1);
        for(unsigned j=0;j<6;++j) {
            EcoMenuOption opt;opt.optionIndex=j+1;opt.omod=Form(300+i*10+j);
            opt.label="Attachment "+std::to_string(j+1);
            cat.options.push_back(opt);
        }
        model.categories.push_back(cat);
    }
    builder.builderRequested_=ticket;
    assert(builder.QueueBuilder(0,ticket));Drain();
    auto& io=ImGui::GetIO();
    io.DisplaySize={1280,900};
    const auto frame=[&](float width) {
        builderItems.clear();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({40,40},ImGuiCond_Always);
        ImGui::SetNextWindowSize({width,780},ImGuiCond_Always);
        ImGui::Begin("Compact Builder fixture",nullptr,
            ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoMove);
        captureBuilder=true;
        builder.DrawBuilder(true,0,ticket);
        captureBuilder=false;
        ImGui::End();ImGui::Render();
    };
    const auto count=[&](std::string_view label) {
        return std::count_if(builderItems.begin(),builderItems.end(),
            [&](const auto& e){return e.label==label;});
    };
    const auto findRows=[&](std::string_view pane) {
        std::vector<BuilderItem> rows;
        for(const auto& item:builderItems)
            if(item.window.find(pane)!=std::string::npos&&item.label=="##entry") rows.push_back(item);
        return rows;
    };
    ImGui::GetCurrentContext()->TestEngineHookItems=true;
    frame(960);frame(960);
    assert(builder.builderCategory_==1&&!builder.builderAttachment_);
    assert(count("Rename")==1&&count("Up")==1&&count("Down")==1&&count("Drag")==0);
    assert(count("ECO menu source")==0&&count("Export menu")==0);
    auto categories=findRows("/categories_"),entries=findRows("/attachments_");
    assert(categories.size()==5&&entries.size()==6);
    assert(entries.front().bounds.Min.x>categories.front().bounds.Min.x);
    const auto click=entries[1].bounds.GetCenter();
    const auto before=posts;
    io.AddMousePosEvent(click.x,click.y);frame(960);
    io.AddMouseButtonEvent(0,true);frame(960);
    io.AddMouseButtonEvent(0,false);frame(960);
    frame(960);
    assert((builder.builderAttachment_==BuilderRowKey{BuilderRowKey::Kind::Attachment,1,2}));
    assert(posts==before&&tasks.empty());
    assert(count("Rename")==2&&count("Up")==2&&count("Down")==2);
    entries=findRows("/attachments_");
    const auto stride=entries[2].bounds.Min.y-entries[1].bounds.Min.y;
    assert(stride<=ImGui::GetFrameHeight()+ImGui::GetStyle().ItemSpacing.y+2);
    io.AddMousePosEvent(-100,-100);frame(350);frame(350);
    categories=findRows("/categories_");entries=findRows("/attachments_");
    assert(!categories.empty()&&!entries.empty());
    assert(entries.front().bounds.Min.y>categories.front().bounds.Min.y);
    assert(count("Rename")==2&&count("Drag")==0);
    assert(count("ECO menu source")==0&&count("Export menu")==0);
    // A name edit or order change must retain the selected identity.
    auto refresh=[&] {
        assert(builder.QueueBuilder(0,ticket));Drain();frame(960);frame(960);
    };
    auto attachment=builder.builderAttachment_;
    model.categories[0].options[1].label="Renamed attachment";
    std::reverse(model.categories[0].options.begin(),model.categories[0].options.end());
    refresh();
    assert(builder.builderCategory_==1&&builder.builderAttachment_==attachment);
    // Recycled indices cannot retain selection after a menu regeneration.
    auto replaced=std::find_if(model.categories[0].options.begin(),model.categories[0].options.end(),
        [&](const auto& option){return option.optionIndex==attachment->option;});
    assert(replaced!=model.categories[0].options.end());
    replaced->omod=Form(999);
    refresh();
    assert(builder.builderCategory_==1&&!builder.builderAttachment_);
    builder.builderCategory_=2;
    builder.builderAttachment_=BuilderRowKey{BuilderRowKey::Kind::Attachment,2,1};
    model.categories[1].persistenceIdentity=Form(888);
    refresh();
    assert(builder.builderCategory_==1&&!builder.builderAttachment_);
    builder.builderCategory_=3;
    builder.builderAttachment_=BuilderRowKey{BuilderRowKey::Kind::Attachment,3,1};
    model.weapon=Form(777);
    refresh();
    assert(builder.builderCategory_==1&&!builder.builderAttachment_);
    // Invalid/duplicate identities must also discard the selection.
    std::optional<std::uint32_t> category=1;
    auto entry=std::optional{BuilderRowKey{BuilderRowKey::Kind::Attachment,1,1}};
    auto ambiguous=model;
    ambiguous.categories[0].options.push_back(ambiguous.categories[0].options.back());
    ReconcileBuilderSelection(model,ambiguous,category,entry);
    assert(category==1&&!entry);
    ambiguous.categories.push_back(ambiguous.categories[0]);
    ReconcileBuilderSelection(model,ambiguous,category,entry);
    assert(!category&&!entry);
    assert(posts==before+4&&tasks.empty());
    ImGui::GetCurrentContext()->TestEngineHookItems=false;
    std::puts("PASS: Builder selection follows actual weapon/category/attachment identity; reorder and rename preserve it, recycled indices and duplicates clear it.");
    std::puts("PASS: actual compact Builder wide and narrow layouts, selected-row controls, collapsed advanced options, selection without mutation.");
}
#endif
static void CheckExclusiveQueue() {
    std::atomic_bool pending=false;
    unsigned ran=0,failed=0;
    std::function<void()> late;
    const auto task=[&]{++ran;};
    const auto error=[&]{++failed;};
    // Queue failure before posting, failure after posting, late cancelled
    // callbacks, duplicate invocation, synchronous execution and exceptions.
    assert(!TryQueueExclusiveTask(pending,[](auto){throw 1;},task,error));
    assert(!pending&&failed==1&&ran==0);
    assert(!TryQueueExclusiveTask(pending,[&](auto fn){late=std::move(fn);throw 1;},task,error));
    assert(!pending&&failed==2&&ran==0);
    std::function<void()> accepted;
    assert(TryQueueExclusiveTask(pending,[&](auto fn){accepted=std::move(fn);},task,error));
    assert(pending&&!TryQueueExclusiveTask(pending,[](auto){assert(false);},task,error));
    late();assert(pending&&ran==0&&failed==2);
    accepted();assert(!pending&&ran==1);
    accepted();assert(!pending&&ran==1);
    assert(TryQueueExclusiveTask(pending,[](auto fn){fn();throw 1;},task,error));
    assert(!pending&&ran==2&&failed==2);
    assert(TryQueueExclusiveTask(pending,[](auto fn){fn();},[]{throw 1;},error));
    assert(!pending&&failed==3);
    assert(TryQueueExclusiveTask(pending,[](auto fn){fn();},[]{throw 1;},[]{throw 2;}));
    assert(!pending);
    std::puts("PASS: exclusive settings queue failure, cancellation, duplicate callback and exception recovery.");
}
static void CheckRefreshAndEdits() {
    using Page=Lifecycle::SettingsPage;
    FusionQamBridge owner;
    auto& builder=owner.builderSettings_;
    assert(owner.state_.allowGame(0));
    assert(owner.state_.settingsFocus(true,Page::Builder));
    auto ticket=owner.state_.settings;
    diagnostics.saveAllowed=true;
    model.valid=true;model.weapon=Form(1);
    EcoMenuCategory cat;cat.categoryIndex=7;cat.persistenceIdentity=Form(2);cat.label="Category##literal";
    EcoMenuOption opt;opt.optionIndex=10;opt.omod=Form(3);opt.label="Option##literal";
    cat.options.push_back(opt);model.categories.push_back(cat);
    assert(builder.QueueBuilder(0,ticket));assert(!builder.QueueBuilder(0,ticket));Drain();
    auto old=builder.builder_;
    assert(old&&old->menu.valid&&old->menu.weapon.formId==1&&!owner.settingsPending_.load());
    ready=false;
    assert(builder.QueueBuilder(0,ticket));Drain();
    const auto failed=builder.builder_;
    assert(failed&&failed!=old&&!failed->menu.valid&&!failed->menu.weapon.formId);
    assert(failed->message.find("could not be read")!=std::string::npos);
    assert(owner.settingsSaveFailed_.load()&&!owner.settingsPending_.load());
    ready=true;
    assert(builder.QueueBuilder(0,ticket));Drain();
    auto fresh=builder.builder_;
    assert(fresh->menu.valid&&fresh!=failed&&!owner.settingsSaveFailed_.load());
    // An old render snapshot cannot replace the newer view with an error.
    auto edit=[](EcoWeaponMenu&,std::string&){++edits;diagnostics.dirty=true;return true;};
    assert(builder.QueueBuilder(0,ticket,old,edit));Drain();
    assert(builder.builder_==fresh&&edits==0&&!owner.settingsSaveFailed_.load());
    // A changed weapon rejects an edit and shows the actual new weapon.
    model.weapon=Form(4);
    assert(builder.QueueBuilder(0,ticket,fresh,edit));Drain();
    assert(edits==0&&builder.builder_->menu.weapon.formId==4&&owner.settingsSaveFailed_.load());
    fresh=builder.builder_;
    saveWorks=false;
    assert(builder.QueueBuilder(0,ticket,fresh,edit));Drain();
    assert(edits==1&&saves==1&&reloads==1&&!diagnostics.dirty);
    assert(owner.settingsSaveFailed_.load());
    fresh=builder.builder_;
    saveWorks=true;
    assert(builder.QueueBuilder(0,ticket,fresh,edit));Drain();
    assert(edits==2&&saves==2&&reloads==1&&!owner.settingsSaveFailed_.load());
    fresh=builder.builder_;
    throwRead=true;
    assert(builder.QueueBuilder(0,ticket));Drain();
    assert(builder.builder_==fresh&&!owner.settingsPending_.load()&&owner.settingsSaveFailed_.load());
    throwRead=false;
    assert(builder.QueueBuilder(0,ticket));Drain();
    assert(builder.builder_!=fresh&&!owner.settingsSaveFailed_.load());
    fresh=builder.builder_;
    assert(builder.QueueBuilder(0,ticket,fresh,[](auto&,auto&)->bool{diagnostics.dirty=true;throw 1;}));Drain();
    assert(!diagnostics.dirty&&reloads==2&&!owner.settingsPending_.load()&&owner.settingsSaveFailed_.load());
    fresh=builder.builder_;
    assert(builder.QueueBuilder(0,ticket,fresh,edit));
    assert(owner.state_.settingsFocus(true,Page::General));Drain();
    assert(edits==2&&builder.builder_==fresh&&!owner.settingsPending_.load());
    std::puts("PASS: actual queued Builder refresh, stale view, changed weapon, save rollback, success, page switch, single pending gate.");
}
struct LabelFrame {
    ImGuiID id{};
    std::vector<ImDrawVert> vertices;
    ImVec2 min{},max{};
};
static LabelFrame Frame(const char* label,bool literal,int row,bool checkbox,float w,bool center=false) {
    auto& style=ImGui::GetStyle();
    style.SelectableTextAlign=center?ImVec2(.5F,0):ImVec2(0,0);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({40,40},ImGuiCond_Always);
    ImGui::SetNextWindowSize({w,240},ImGuiCond_Always);
    ImGui::Begin("Fixture",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoMove);
    ImGui::PushID(row);
    if(checkbox){bool shown=true;ImGui::Checkbox("##shown",&shown);ImGui::SameLine();}
    auto* dl=ImGui::GetWindowDrawList();const int start=dl->VtxBuffer.Size;
    const auto width=std::max(1.0F,ImGui::GetContentRegionAvail().x);
    if(literal)SelectBuilderLabel(label,false);
    else ImGui::Selectable(label,false,0,{width,ImGui::GetFontSize()});
    LabelFrame result;
    result.id=ImGui::GetItemID();result.min=ImGui::GetItemRectMin();result.max=ImGui::GetItemRectMax();
    result.vertices.assign(dl->VtxBuffer.Data+start,dl->VtxBuffer.Data+dl->VtxBuffer.Size);
    ImGui::PopID();ImGui::End();ImGui::Render();return result;
}
static void CompareVertices(const LabelFrame& a,const LabelFrame& b) {
    assert(a.vertices.size()==b.vertices.size());
    assert(a.min.x==b.min.x&&a.min.y==b.min.y&&a.max.x==b.max.x&&a.max.y==b.max.y);
    for(std::size_t i=0;i<a.vertices.size();++i) {
        const auto& x=a.vertices[i];const auto& y=b.vertices[i];
        if(!(x.pos.x==y.pos.x&&x.pos.y==y.pos.y&&x.uv.x==y.uv.x&&x.uv.y==y.uv.y&&x.col==y.col)) {
            std::fprintf(stderr,"vertex %zu native (%g,%g) (%g,%g) %x vs literal (%g,%g) (%g,%g) %x\n",
                i,x.pos.x,x.pos.y,x.uv.x,x.uv.y,x.col,y.pos.x,y.pos.y,y.uv.x,y.uv.y,y.col);
            assert(false);
        }
    }
}
int main() {
    CheckExclusiveQueue();
    CheckRefreshAndEdits();
    IMGUI_CHECKVERSION();ImGui::CreateContext();
    auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;io.DisplaySize={1280,720};
    io.DeltaTime=1.0F/60.0F;
    unsigned char* pixels=nullptr;int w=0,h=0;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);assert(pixels&&w&&h);
    Frame("warm",true,1,false,480);
    {
        FusionQamBridge owner;
        auto& builder=owner.builderSettings_;
        assert(owner.state_.allowGame(0));
        assert(owner.state_.settingsFocus(true,Lifecycle::SettingsPage::Builder));
        const auto ticket=owner.state_.settings;
        throwPost=true;
        const auto before=posts;
        for(unsigned i=0;i<2;++i) {
            ImGui::NewFrame();
            ImGui::SetNextWindowSize({480,300},ImGuiCond_Always);
            ImGui::Begin("Builder failure fixture",nullptr,ImGuiWindowFlags_NoSavedSettings);
            builder.DrawBuilder(true,0,ticket);
            ImGui::End();ImGui::Render();
            assert(!owner.settingsPending_.load()&&owner.settingsSaveFailed_.load()&&builder.builderRequested_==ticket);
        }
        assert(posts==before+1);
        throwPost=false;
        assert(builder.QueueBuilder(0,ticket));Drain();
        assert(builder.builder_&&!owner.settingsSaveFailed_.load());
        std::puts("PASS: failed initial Builder refresh does not retry each render frame; explicit refresh recovers.");
    }
    for(bool checkbox:{false,true})for(bool center:{false,true}) {
        auto a=Frame("Ordinary label",false,1,checkbox,480,center);
        auto b=Frame("Ordinary label",true,1,checkbox,480,center);
        std::fprintf(stderr,"checkbox=%d centered=%d\n",checkbox,center);
        CompareVertices(a,b);
    }
    auto literal=Frame("A##B",true,1,true,480);
    auto truncated=Frame("A##B",false,1,true,480);
    assert(literal.vertices.size()==16&&truncated.vertices.size()==4);
    auto renamed=Frame("Replacement",true,1,true,480);
    auto other=Frame("A##B",true,2,true,480);
    assert(literal.id==renamed.id&&literal.id!=other.id);
    std::string longName(256,'M');
    auto narrow=Frame(longName.c_str(),true,1,true,110);
    assert(!narrow.vertices.empty()&&narrow.vertices.size()<256*4);
    for(const auto& v:narrow.vertices)assert(v.pos.x>=narrow.min.x&&v.pos.x<=narrow.max.x);
#ifdef IMGUI_ENABLE_TEST_ENGINE
    CheckCompactBuilder();
#endif
    ImGui::DestroyContext();
    std::puts("PASS: literal ## labels, stable unique IDs, native label geometry with/without checkbox and centered theme, narrow clipping.");
}
