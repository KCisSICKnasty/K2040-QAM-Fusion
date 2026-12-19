#include "BuilderPolicy.h"
#include <cassert>
using namespace k2040;
using namespace k2040::fusion_qam;
static FormRef Form(unsigned id) {
    FormRef f;f.formId=id;f.persistentKey="Test.esm:"+std::to_string(id);
    f.persistentIdentityValid=true;return f;
}
int main() {
    EcoWeaponMenu menu;menu.valid=true;menu.weapon=Form(1);
    EcoMenuCategory cat;cat.categoryIndex=7;cat.persistenceIdentity=Form(2);
    EcoMenuOption a,b;a.optionIndex=10;a.omod=Form(3);b.optionIndex=20;b.omod=Form(4);
    cat.options={a,b};menu.categories={cat};
    assert(SameBuilderStructure(menu,menu));
    auto other=menu;other.weapon=Form(9);assert(!SameBuilderStructure(menu,other));
    other=menu;other.weapon.persistentKey="other";assert(!SameBuilderStructure(menu,other));
    other=menu;other.runtimeGenerated=true;assert(!SameBuilderStructure(menu,other));
    other=menu;other.categories[0].persistenceIdentity=Form(9);assert(!SameBuilderStructure(menu,other));
    other=menu;other.categories[0].options[0].omod=Form(9);assert(!SameBuilderStructure(menu,other));
    other=menu;other.categories[0].options[0].optionIndex=20;assert(!SameBuilderStructure(other,other));
    other=menu;other.categories.push_back(cat);assert(!SameBuilderStructure(other,other));
    other=menu;auto& options=other.categories[0].options;
    const auto index=[](const auto& opt){return opt.optionIndex;};
    assert(!MoveBuilderItem(options,10,-1,index));
    assert(!MoveBuilderItem(options,20,1,index));
    assert(!MoveBuilderItem(options,999,1,index));
    assert(!MoveBuilderItem(options,10,2,index));
    auto duplicates=options;
    duplicates.push_back(duplicates.front());
    assert(!MoveBuilderItem(duplicates,10,1,index));
    assert(duplicates.front().optionIndex==10 && duplicates.back().optionIndex==10);

    assert(MoveBuilderItem(options,10,1,index)&&options[0].optionIndex==20);
    assert(!SameBuilderStructure(menu,other));
    assert(MoveBuilderItem(options,10,-1,index)&&SameBuilderStructure(menu,other));
    other=menu;other.valid=false;other.categories.clear();
    assert(SameBuilderStructure(other,other)&&!SameBuilderStructure(other,menu));
    assert(ValidBuilderLabel("")&&ValidBuilderLabel("A new name"));
    assert(ValidBuilderLabel(std::string(256,'a'))&&!ValidBuilderLabel(std::string(257,'a')));
    assert(!ValidBuilderLabel("bad\nname"));
    using Kind=BuilderRowKey::Kind;
    const BuilderRowKey catA{Kind::Category,7,0},catB{Kind::Category,8,0};
    const BuilderRowKey optA{Kind::Attachment,7,10},optB{Kind::Attachment,7,20};
    BuilderDragPayload drag{4,5,6,optA};
    assert(BuilderDropMatches(drag,4,5,6,optB));
    assert(!BuilderDropMatches(drag,4,5,6,optA));
    assert(!BuilderDropMatches(drag,4,5,6,{Kind::Attachment,8,20}));
    assert(!BuilderDropMatches(drag,4,5,6,catA));
    assert(!BuilderDropMatches(drag,3,5,6,optB));
    assert(!BuilderDropMatches(drag,4,3,6,optB));
    assert(!BuilderDropMatches(drag,4,5,3,optB));
    drag.row=catA;
    assert(BuilderDropMatches(drag,4,5,6,catB));
    assert(!BuilderDropMatches(drag,4,5,6,optB));
    auto swapped=cat.options;
    assert(SwapBuilderItems(swapped,10,20,index)&&swapped[0].optionIndex==20);
    assert(SwapBuilderItems(swapped,20,10,index)&&swapped[0].optionIndex==10);
    assert(!SwapBuilderItems(swapped,10,999,index));
    assert(!SwapBuilderItems(swapped,10,10,index));
    swapped.push_back(swapped.front());
    assert(!SwapBuilderItems(swapped,10,20,index));
    assert(swapped[0].optionIndex==10&&swapped[1].optionIndex==20);
    const std::string longName(257,'a');
    assert(BuilderRenameInitial("Original")=="Original");
    assert(BuilderRenameInitial(longName).empty());
    assert(!BuilderRenameChanged(longName,""));
    assert(BuilderRenameChanged(longName,"Replacement"));
    assert(!BuilderRenameChanged("Original","Original"));
    assert(BuilderRenameChanged("Custom",""));
    assert(!BuilderRenameChanged("Original",longName));
    assert(!BuilderRenameChanged("Original","bad\nname"));
    assert(BuilderRenameChanged("Original","Name##literal"));
}
