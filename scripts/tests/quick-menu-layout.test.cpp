#include "QuickMenuLayoutPolicy.h"
#include <cassert>
using namespace k2040;
using namespace k2040::fusion_qam;
int main() {
    for (auto mode : {Presentation::Cascade, Presentation::Horizontal, Presentation::Radial,
        Presentation::Hybrid, Presentation::Orbit, Presentation::Clock})
        assert(ParsePresentation(PresentationName(mode)) == mode);
    static_assert(Ported(Presentation::Cascade) && Ported(Presentation::Horizontal));
    static_assert(Ported(Presentation::Radial) && Ported(Presentation::Hybrid) &&
        Ported(Presentation::Orbit) && Ported(Presentation::Clock));
    EcoMenuOption ready;
    ready.optionIndex = 99;
    ready.isSelectable = ready.isStructurallyValid = true;
    assert(Actionable(ready));
    auto blocked = ready; blocked.isSelectable = false; assert(!Actionable(blocked));
    auto hidden = ready; hidden.userHidden = true; assert(!Actionable(hidden));
    auto installed = ready; installed.isInstalled = true; assert(!Actionable(installed));
    auto implicit = ready; implicit.isDefaultApplied = true; assert(!Actionable(implicit));
    EcoMenuCategory a; a.categoryIndex = 12; a.hasVisibleOptions = true; a.options = {ready};
    EcoMenuCategory b = a; b.categoryIndex = 48;
    EcoMenuCategory c = a; c.categoryIndex = 60; c.options = {hidden};
    EcoWeaponMenu menu; menu.categories = {a,b,c};
    std::optional<std::uint32_t> selected;
    assert(ResolveCategory(menu, selected)->categoryIndex == 12 && selected == 12);
    selected = 48;
    std::reverse(menu.categories.begin(), menu.categories.end());
    assert(ResolveCategory(menu, selected)->categoryIndex == 48 && selected == 48);
    menu.categories[1].userHidden = true;
    assert(ResolveCategory(menu, selected)->categoryIndex == 12 && selected == 12);
    menu.categories[2].userHidden = true;
    assert(!ResolveCategory(menu, selected) && !selected);
    const RowIds ids{4, 17, 91};
    std::optional<std::uint32_t> row;
    ResolveRowCursor(ids, row);
    assert(row == 4 && !CanStepRow(ids, row, -1));
    assert(!StepRow(ids, row, -1));
    assert(StepRow(ids, row, 1) && row == 17);
    assert(StepRow(ids, row, 1) && row == 91);
    assert(!StepRow(ids, row, 1) && row == 91);
    assert(StepRow(ids, row, -1) && row == 17);
    ResolveRowCursor(RowIds{91,17,4}, row);
    assert(row == 17);
    ResolveRowCursor(RowIds{91,4}, row, 4);
    assert(row == 4);
    ResolveRowCursor(RowIds{}, row);
    assert(!row && !StepRow({}, row, 1));
    ResolveRowCursor(RowIds{80}, row);
    assert(row == 80 && !CanStepRow({80}, row, 1) && !CanStepRow({80}, row, -1));

    EcoMenuCategory d = a;
    d.categoryIndex = 42;
    ready.optionIndex = 11;
    installed.optionIndex = 33;
    hidden.optionIndex = 45;
    blocked.optionIndex = 87;
    d.options = {ready, installed, hidden, blocked};
    assert((VisibleOptionIds(d) == RowIds{11,33,87}));
    assert(CountVisibleOptions(d)==3);
    unsigned measured=0;
    const auto cards=MeasureVisibleCards(d.options,[](const auto& o){return o.optionIndex;},
        [&](const auto& o){++measured;return static_cast<float>(o.optionIndex);});
    assert(measured==3&&cards.size()==3&&cards[0].id==11&&cards[1].length==33&&cards[2].id==87);
    EcoWeaponMenu horizontalMenu; horizontalMenu.categories = {d,c};
    assert((VisibleCategoryIds(horizontalMenu) == RowIds{42}));
    assert(CountVisibleCategories(horizontalMenu)==1);
    HorizontalCursor cursor;
    cursor.Sync(d);
    assert(cursor.category == 42 && cursor.option == 33);
    assert(StepRow(VisibleOptionIds(d),cursor.option,1) && cursor.option == 87);
    assert(!Actionable(blocked));
    cursor.Sync(d);
    assert(cursor.option == 87);
    d.options.pop_back();
    cursor.Sync(d);
    assert(cursor.option == 33);
    d.categoryIndex = 43;
    cursor.Sync(d);
    assert(cursor.category == 43 && cursor.option == 33);
}
