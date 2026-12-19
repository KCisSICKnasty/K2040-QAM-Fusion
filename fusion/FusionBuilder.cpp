#include "FusionQamBridge.h"
#include "FusionTaskQueue.h"
#include <fusionui/Settings.h>
#include <imgui.h>
#include <algorithm>
#include <cstring>

namespace k2040 {
    namespace {
        using namespace fusion_qam;
        EcoWeaponMenu ReadBuilderMenu() {
            const auto weapon=GetEquippedWeaponInfo();
            if(!weapon.hasWeapon) return {};
            auto menu=BuildEcoWeaponMenu_ReadOnly(weapon,true);
            if(!menu.weapon.formId) menu.weapon=weapon.weapon;
            if(menu.valid) ApplyVisibilityPreferences(menu);
            return menu;
        }
        EcoMenuCategory* Category(EcoWeaponMenu& menu,std::uint32_t id) {
            auto found=std::find_if(menu.categories.begin(),menu.categories.end(),
                [=](const auto& c){return c.categoryIndex==id;});
            return found==menu.categories.end()?nullptr:&*found;
        }
        bool SelectBuilderLabel(const char* label,bool selected,float requestedWidth=0) {
            const auto available=ImGui::GetContentRegionAvail().x;
            const auto width=std::max(1.0F,requestedWidth>0?std::min(requestedWidth,available):available);
            const auto height=ImGui::GetFontSize();
            const bool clicked=ImGui::Selectable("##entry",selected,0,{width,height});
            if(!ImGui::IsItemVisible()) return clicked;
            // Undo Selectable's half-spacing padding to recover its text
            // origin, including the baseline of a preceding checkbox.
            const auto& style=ImGui::GetStyle();
            const auto min=ImGui::GetItemRectMin();
            auto origin=min;
            origin.x+=static_cast<int>(style.ItemSpacing.x*.5F);
            origin.y+=static_cast<int>(style.ItemSpacing.y*.5F);
            const ImVec4 clip{min.x,min.y,min.x+width+style.ItemSpacing.x,min.y+height+style.ItemSpacing.y};
            const auto size=ImGui::CalcTextSize(label);
            const bool clipped=origin.x+size.x>=clip.z || origin.y+size.y>=clip.w;
            origin.x+=std::max(0.0F,width-size.x)*style.SelectableTextAlign.x;
            origin.y+=std::max(0.0F,height-size.y)*style.SelectableTextAlign.y;
            ImGui::GetWindowDrawList()->AddText(nullptr,0,origin,
                ImGui::GetColorU32(ImGuiCol_Text),label,nullptr,0,clipped?&clip:nullptr);
            return clicked;
        }
        EcoMenuOption* Option(EcoWeaponMenu& menu,std::uint32_t cat,std::uint32_t id) {
            auto* c=Category(menu,cat);
            if(!c) return nullptr;
            auto found=std::find_if(c->options.begin(),c->options.end(),[=](const auto& o){return o.optionIndex==id;});
            return found==c->options.end()?nullptr:&*found;
        }
    }

    bool FusionQamBridge::SettingsClient::QueueBuilder(std::uint64_t game,std::uint64_t ticket,
        std::shared_ptr<const BuilderView> expected,BuilderEdit edit) {
        if(owner_.settingsPending_.load()) return false;
        const auto generation=++builderGeneration_;
        return QueuePendingSettings(game,ticket,[this,game,ticket,generation,expected=std::move(expected),edit=std::move(edit)] {
            auto& owner=owner_;
            auto current=[&] {
                std::lock_guard lock(owner.mutex_);
                return owner.state_.settingsPage==page_ && owner.state_.settingsCurrent(game,ticket) &&
                    (!expected||expected==builder_);
            };
            const auto sameGame=[&] {
                std::lock_guard lock(owner.mutex_);
                return owner.state_.eligible&&owner.state_.game==game;
            };
            auto result=std::make_shared<BuilderView>();
            result->game=game;result->ticket=ticket;result->generation=generation;
            bool failed=false;
            if(current()&&owner.ValidateReadyGame(game)) {
                auto menu=ReadBuilderMenu();
                if(edit) {
                    if(!expected||!SameBuilderStructure(expected->menu,menu)) {
                        failed=true;result->message="The equipped weapon or menu changed. Review the refreshed menu.";
                    } else if(!GetUserSettingsDiagnostics().saveAllowed||GetUserSettingsDiagnostics().dirty) {
                        failed=true;result->message="Preferences are not ready for a safe edit.";
                    } else if(!current()) {
                        failed=true;
                    } else {
                        // The original preferences backend owns the file
                        // format and identity validation; Builder never
                        // calls the equipment mutation API.
                        try {
                            RegisterOrUpdateWeapon(menu);
                            if(!current()) {
                                failed=true;
                            } else if(!IsWeaponRegistered(menu.weapon)) {
                                failed=true;result->message="This weapon cannot be registered safely.";
                            } else {
                                failed=!edit(menu,result->message);
                                if(!sameGame()) return;
                                if(!failed&&GetUserSettingsDiagnostics().dirty)
                                    failed=!SaveUserPreferences();
                            }
                        } catch(...) {
                            failed=true;result->message="Change could not be saved.";
                        }
                        if(!sameGame()) return;
                        if(failed&&GetUserSettingsDiagnostics().dirty) {
                            // Restore only the clean pre-edit document in
                            // the same eligible game.
                            LoadUserPreferences();
                            ValidateUserPreferencesAgainstLoadedForms();
                        }
                        if(failed&&result->message.empty()) result->message="Change could not be saved.";
                        if(!failed&&result->message.empty()) result->message="Saved.";
                        if(!sameGame()) return;
                        owner.SyncSettings();
                        if(!sameGame()) return;
                        menu=ReadBuilderMenu();
                    }
                }
                result->menu=std::move(menu);
                if(result->menu.weapon.formId) {
                    const auto& weapon=result->menu.weapon;
                    result->source=GetAuthoredMenuOverride(weapon);
                    result->brackets=GetBracketedTextOverride(weapon);
                    result->unsafeSwaps=GetForceUnsafeSwaps(weapon);
                    if(result->menu.valid) {
                        result->profiles=FindWeaponMenuProfiles(weapon);
                        for(const auto& cat:result->menu.categories) {
                            if(IsCategoryHidden(weapon,cat)) result->hiddenCategories.insert(cat.categoryIndex);
                            for(const auto& opt:cat.options)
                                if(IsOptionHidden(weapon,opt.omod)) result->hiddenOptions.insert(opt.omod.formId);
                        }
                    }
                }
                if(result->message.empty()&&!result->menu.valid)
                    result->message="Equip a supported weapon, then refresh.";
            } else {
                failed=true;
                result->message="The equipped weapon could not be read. Load a game and refresh.";
            }
            {
                std::lock_guard lock(owner.mutex_);
                if(owner.state_.settingsPage==page_ && owner.state_.settingsCurrent(game,ticket) &&
                    (!expected||expected==builder_)) {
                    builder_=std::move(result);
                    owner.settingsSaveFailed_.store(failed);
                }
            }
        });
    }

    void FusionQamBridge::SettingsClient::DrawBuilder(bool canEdit,std::uint64_t game,std::uint64_t ticket) {
        if(!fusionui::SettingsMatches("Menu Builder",BuilderHelp)) return;
        if(builderRequested_!=ticket) {
            builderCategory_.reset();builderAttachment_.reset();builderProfile_.clear();builderRename_.reset();
            builderRendered_.reset();
            if(canEdit) {
                if(QueueBuilder(game,ticket)||owner_.settingsSaveFailed_.load())
                    builderRequested_=ticket;
            }
        }
        std::shared_ptr<const BuilderView> view;
        {std::lock_guard lock(owner_.mutex_);view=builder_;}
        const bool writable=canEdit&&!owner_.settingsPending_.load();
        ImGui::BeginDisabled(!writable||builderRename_.has_value());
        if(ImGui::Button("Refresh equipped weapon") && QueueBuilder(game,ticket)) builderRequested_=ticket;
        ImGui::EndDisabled();
        if(!view||view->game!=game||view->ticket!=ticket) {
            const char* status=owner_.settingsPending_.load()?"Loading equipped weapon...":
                (builderRequested_==ticket&&owner_.settingsSaveFailed_.load())?
                    "Could not read the equipped weapon. Refresh to retry.":
                    (canEdit?"Refresh equipped weapon.":"Load a game to edit the Builder.");
            ImGui::TextDisabled("%s",status);
            return;
        }
        if(builderRendered_!=view) {
            if(builderRendered_) {
                const auto& before=builderRendered_->menu;
                if(!SameBuilderWeapon(before,view->menu)) builderProfile_.clear();
                ReconcileBuilderSelection(before,view->menu,builderCategory_,builderAttachment_);
            }
            builderRendered_=view;
        }
        if(builderRename_ && builderRenameGeneration_!=view->generation) builderRename_.reset();
        const auto& menu=view->menu;
        const float width=ImGui::GetContentRegionAvail().x, unit=ImGui::GetFrameHeight();
        const auto& style=ImGui::GetStyle();
        // Keep the weapon identity and source together on wide panels.
        ImGui::TextWrapped("%s",menu.weapon.formId?menu.weapon.displayName.c_str():"No equipped weapon");
        if(menu.weapon.formId&&width>=ImGui::CalcTextSize(menu.weapon.displayName.c_str()).x+unit*10)
            ImGui::SameLine();
        if(menu.weapon.formId) ImGui::TextDisabled("%s",menu.runtimeGenerated?"Generated menu":"Authored menu");
        if(!view->message.empty()) ImGui::TextWrapped("%s",view->message.c_str());
        if(!menu.weapon.formId) return;
        const bool staleFailure=owner_.settingsSaveFailed_.load()&&view->generation!=builderGeneration_;
        if(staleFailure) ImGui::TextWrapped("Last Builder request failed. Refresh before editing.");
        const bool weaponEditable=writable&&!staleFailure&&StableForm(menu.weapon);
        const auto submit=[&](BuilderEdit edit) {
            return QueueBuilder(game,ticket,view,std::move(edit));
        };
        // One compact toolbar for frequent edits; less common weapon
        // overrides and file/profile operations stay collapsed by default.
        ImGui::BeginDisabled(!weaponEditable||builderRename_.has_value()||!menu.valid);
        if(ImGui::Button("Show all")) submit([](auto& m,auto&){return ResetWeaponVisibility(m.weapon);});
        ImGui::SameLine();
        if(ImGui::Button("Reset order")) submit([](auto& m,auto&){return ResetWeaponOrder(m.weapon);});
        if(width>=unit*17) ImGui::SameLine();
        if(ImGui::Button("Reset names")) submit([](auto& m,auto&){return ResetWeaponLabels(m.weapon);});
        ImGui::EndDisabled();
        if(ImGui::CollapsingHeader("Weapon options and profiles")) {
            ImGui::BeginDisabled(!weaponEditable||builderRename_.has_value());
            const auto comboWidth=std::max(unit*5,std::min(width*.55F,unit*24));
            const char* sources[]={"Use global setting","Force ECO patch","Force generated menu"};
            int source=static_cast<int>(view->source);
            ImGui::SetNextItemWidth(comboWidth);
            if(ImGui::Combo("ECO menu source",&source,sources,3))
                submit([source](auto& m,auto&){return SetAuthoredMenuOverride(m.weapon,static_cast<AuthoredMenuOverride>(source));});
            ImGui::BeginDisabled(!menu.valid);
            const char* brackets[]={"Use global setting","Hide for this weapon","Show for this weapon"};
            int bracket=static_cast<int>(view->brackets);
            ImGui::SetNextItemWidth(comboWidth);
            if(ImGui::Combo("Bracketed text",&bracket,brackets,3))
                submit([bracket](auto& m,auto&){return SetBracketedTextOverride(m.weapon,static_cast<BracketedTextOverride>(bracket));});
            bool hidden=menu.userHidden;
            if(ImGui::Checkbox("Hide weapon from QAM",&hidden))
                submit([hidden](auto& m,auto&){return SetWeaponHidden(m.weapon,hidden);});
            bool unsafe=view->unsafeSwaps;
            if(ImGui::Checkbox("Force unsafe swaps (advanced)",&unsafe))
                submit([unsafe](auto& m,auto&){return SetForceUnsafeSwaps(m.weapon,unsafe);});
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Only bypasses a dependency-cycle refusal. Other live safety checks remain active.");
            if(ImGui::Button("Export menu"))
                submit([](auto& m,auto& message){const auto r=ExportWeaponMenuProfile(m);message=r.message;return r.success;});
            const auto profileSelected=std::find_if(view->profiles.profiles.begin(),view->profiles.profiles.end(),
                [&](const auto& p){return p.fileName==builderProfile_;});
            if(profileSelected==view->profiles.profiles.end()) builderProfile_.clear();
            ImGui::SetNextItemWidth(comboWidth);
            if(ImGui::BeginCombo("Import profile",profileSelected==view->profiles.profiles.end()?"Select profile":profileSelected->profileName.c_str())) {
                for(const auto& profile:view->profiles.profiles) {
                    ImGui::PushID(profile.fileName.c_str());
                    if(SelectBuilderLabel(profile.profileName.c_str(),builderProfile_==profile.fileName)) builderProfile_=profile.fileName;
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            ImGui::BeginDisabled(builderProfile_.empty());
            if(ImGui::Button("Import selected profile")) {
                submit([file=builderProfile_](auto& m,auto& message){
                    const auto r=ImportWeaponMenuProfile(m,file);message=r.message;return r.success;
                });
            }
            ImGui::EndDisabled();
            ImGui::TextDisabled("Import replaces this weapon's saved menu preferences.");
            ImGui::EndDisabled();
            ImGui::EndDisabled();
        }
        if(!menu.valid) {
            ImGui::TextWrapped("This weapon has no valid editable menu.");
            return;
        }

        using Kind=BuilderRowKey::Kind;
        const auto toggle=[&](BuilderRowKey key,bool hide) {
            return submit([key,hide](auto& m,auto&){
                if(key.kind==Kind::Category) {auto* c=Category(m,key.category);return c&&SetCategoryHidden(m.weapon,*c,hide);}
                auto* o=Option(m,key.category,key.option);return o&&SetOptionHidden(m.weapon,o->omod,hide);
            });
        };
        const auto rename=[&](BuilderRowKey key,std::string name) {
            return submit([key,name=std::move(name)](auto& m,auto&){
                if(key.kind==Kind::Category) {auto* c=Category(m,key.category);return c&&SetCategoryLabel(m.weapon,*c,name);}
                auto* o=Option(m,key.category,key.option);return o&&SetOptionLabel(m.weapon,*o,name);
            });
        };
        const auto move=[&](BuilderRowKey key,int direction) {
            submit([key,direction](auto& m,auto&){
                if(key.kind==Kind::Category) return MoveBuilderItem(m.categories,key.category,direction,
                    [](const auto& c){return c.categoryIndex;})&&SaveMenuOrder(m);
                auto* c=Category(m,key.category);return c&&MoveBuilderItem(c->options,key.option,direction,
                    [](const auto& o){return o.optionIndex;})&&SaveMenuOrder(m);
            });
        };
        const auto drop=[&](BuilderRowKey from,BuilderRowKey to) {
            submit([from,to](auto& m,auto&){
                if(to.kind==Kind::Category) return SwapBuilderItems(m.categories,from.category,to.category,
                    [](const auto& c){return c.categoryIndex;})&&SaveMenuOrder(m);
                auto* c=Category(m,to.category);return c&&SwapBuilderItems(c->options,from.option,to.option,
                    [](const auto& o){return o.optionIndex;})&&SaveMenuOrder(m);
            });
        };
        // The labels and frame style are constant across rows in this draw.
        const auto buttonWidth=[&](const char* text) {
            return ImGui::CalcTextSize(text).x+style.FramePadding.x*2;
        };
        const float actionsWidth=buttonWidth("Rename")+buttonWidth("Up")+buttonWidth("Down")+style.ItemSpacing.x*3;
        const auto drawRow=[&](BuilderRowKey key,const std::string& label,bool hidden,const char* inherited,
            bool stable,bool customized,std::size_t index,std::size_t count) {
            const bool category=key.kind==Kind::Category;
            const bool selected=category?builderCategory_==key.category:builderAttachment_==key;
            const bool editable=weaponEditable&&stable&&!owner_.settingsPending_.load();
            const bool rowActions=editable&&!builderRename_;
            ImGui::PushID(static_cast<int>(key.category));
            if(!category) ImGui::PushID(static_cast<int>(key.option));
            ImGui::BeginDisabled(!rowActions);
            bool shown=!hidden;
            if(ImGui::Checkbox("##shown",&shown)) toggle(key,!shown);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Show or hide this entry. Parent visibility still applies.");
            ImGui::EndDisabled();
            ImGui::SameLine();
            const float remaining=ImGui::GetContentRegionAvail().x;
            const bool inlineActions=selected&&remaining>=actionsWidth+unit*5;
            ImGui::BeginDisabled(builderRename_.has_value()||(!category&&!rowActions));
            if(SelectBuilderLabel(label.empty()?"Unnamed entry":label.c_str(),selected,
                    inlineActions?remaining-actionsWidth:remaining)) {
                if(category) {
                    if(builderCategory_!=key.category) builderAttachment_.reset();
                    builderCategory_=key.category;
                } else builderAttachment_=key;
            }
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s%s%s%s",label.c_str(),
                customized?" (custom name)":"",inherited?" - ":"",inherited?inherited:"");
            if(rowActions&&ImGui::BeginDragDropTarget()) {
                if(const auto* payload=ImGui::AcceptDragDropPayload("K2040_QAM_BUILDER_ROW")) {
                    if(payload->IsDelivery() && payload->DataSize==sizeof(BuilderDragPayload)) {
                        BuilderDragPayload drag{};
                        std::memcpy(&drag,payload->Data,sizeof(drag));
                        if(BuilderDropMatches(drag,view->generation,game,ticket,key)) drop(drag.row,key);
                    }
                }
                ImGui::EndDragDropTarget();
            }
            if(rowActions&&ImGui::BeginDragDropSource()) {
                const BuilderDragPayload drag{view->generation,game,ticket,key};
                ImGui::SetDragDropPayload("K2040_QAM_BUILDER_ROW",&drag,sizeof(drag),ImGuiCond_Once);
                ImGui::TextUnformatted(label.c_str());
                ImGui::EndDragDropSource();
            }
            ImGui::EndDisabled();
            if(selected) {
                if(inlineActions) ImGui::SameLine();
                ImGui::BeginDisabled(!rowActions);
                if(ImGui::Button("Rename")) {
                    builderRename_=key;builderRenameGeneration_=view->generation;builderRenameFocus_=true;
                    builderName_.fill(0);
                    const auto initial=BuilderRenameInitial(label);
                    std::copy(initial.begin(),initial.end(),builderName_.begin());
                }
                // Fallback wraps the actions only when a narrow host panel
                // cannot fit the label and controls on the same row.
                if(inlineActions||remaining>=actionsWidth) ImGui::SameLine();
                ImGui::BeginDisabled(index==0);
                if(ImGui::Button("Up")) move(key,-1);
                ImGui::EndDisabled();
                if(inlineActions||remaining>=actionsWidth) ImGui::SameLine();
                ImGui::BeginDisabled(index+1==count);
                if(ImGui::Button("Down")) move(key,1);
                ImGui::EndDisabled();
                ImGui::EndDisabled();
            }
            if(builderRename_==key) {
                ImGui::BeginDisabled(!editable);
                if(label.size()>BuilderLabelLimit) ImGui::TextDisabled("Original name is too long to edit; enter a replacement.");
                if(builderRenameFocus_) {ImGui::SetKeyboardFocusHere();builderRenameFocus_=false;}
                ImGui::SetNextItemWidth(-1);
                const bool enter=ImGui::InputText("##name",builderName_.data(),builderName_.size(),ImGuiInputTextFlags_EnterReturnsTrue);
                const bool cancel=ImGui::IsKeyPressed(ImGuiKey_Escape,false);
                const bool changed=ImGui::IsItemDeactivatedAfterEdit();
                const bool ended=ImGui::IsItemDeactivated();
                if(cancel || enter || ended) {
                    const std::string name(builderName_.data());
                    if(editable && !cancel && (enter||changed) && BuilderRenameChanged(label,name)) rename(key,name);
                    builderRename_.reset();
                }
                ImGui::EndDisabled();
            }
            if(!category) ImGui::PopID();
            ImGui::PopID();
        };

        // Preserve the original Builder's category/entry split, with
        // stacked panes when the host settings panel is narrow.
        auto selected=std::find_if(menu.categories.begin(),menu.categories.end(),
            [&](const auto& c){return builderCategory_==c.categoryIndex;});
        if(selected==menu.categories.end()) {
            builderCategory_=menu.categories.empty()?std::optional<std::uint32_t>{}:std::optional{menu.categories.front().categoryIndex};
            builderAttachment_.reset();
        }
        const auto categoryBeforeDraw=builderCategory_;
        ImGui::TextDisabled("Select a name to edit. Check to show. Drag to reorder.");
        const bool split=width>=unit*25;
        const float avail=ImGui::GetContentRegionAvail().y;
        const float height=std::max(unit*8,avail-unit);
        const auto flags=ImGuiChildFlags_Borders|ImGuiChildFlags_NavFlattened;
        if(ImGui::BeginChild("categories",{split?width*.43F:0.0F,split?height:std::max(unit*6,height*.40F)},flags)) {
            ImGui::SeparatorText("Categories");
            if(menu.userHidden) ImGui::TextDisabled("Weapon hidden");
            for(std::size_t i=0;i<menu.categories.size();++i) {
                const auto& c=menu.categories[i];
                drawRow({Kind::Category,c.categoryIndex,0},c.label,view->hiddenCategories.contains(c.categoryIndex),
                    menu.userHidden?"Weapon hidden":nullptr,StableForm(CategoryIdentity(c)),c.labelCustomized,i,menu.categories.size());
            }
            if(menu.categories.empty()) ImGui::TextDisabled("No editable categories.");
        }
        ImGui::EndChild();
        if(split) ImGui::SameLine();
        if(ImGui::BeginChild("attachments",{0,split?height:std::max(unit*8,height*.60F)},flags)) {
            ImGui::SeparatorText("Entries");
            if(categoryBeforeDraw!=builderCategory_||selected==menu.categories.end())
                selected=std::find_if(menu.categories.begin(),menu.categories.end(),[&](const auto& c){return builderCategory_==c.categoryIndex;});
            if(selected!=menu.categories.end()) {
                const auto& cat=*selected;
                const char* inherited=menu.userHidden?"Weapon hidden":
                    (view->hiddenCategories.contains(cat.categoryIndex)?"Category hidden":nullptr);
                ImGui::TextWrapped("%s (%zu)",cat.label.c_str(),cat.options.size());
                if(inherited) ImGui::TextDisabled("%s",inherited);
                for(std::size_t i=0;i<cat.options.size();++i) {
                    const auto& o=cat.options[i];
                    drawRow({Kind::Attachment,cat.categoryIndex,o.optionIndex},o.label,view->hiddenOptions.contains(o.omod.formId),
                        inherited,StableForm(o.omod),o.labelCustomized,i,cat.options.size());
                }
                if(cat.options.empty()) ImGui::TextDisabled("No editable entries.");
            } else ImGui::TextDisabled("Select a category.");
        }
        ImGui::EndChild();
    }
}
