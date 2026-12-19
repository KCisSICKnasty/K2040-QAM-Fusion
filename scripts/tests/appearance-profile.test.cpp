#include "AppearanceProfiles.h"
#include <cassert>
using namespace k2040;
using namespace k2040::fusion_qam;
int main() {
    assert(SimplifyLabel("Standard Receiver","Receiver",true)=="Standard");
    assert(SimplifyLabel("Glow Sights","Sight",true)=="Glow");
    assert(SimplifyLabel("Reflex Sight","Sights",true)=="Reflex");
    assert(SimplifyLabel("Large Quick Eject Mag","Magazine",true)=="Large Quick Eject");
    assert(SimplifyLabel("Quick Eject Mags","Magazines",true)=="Quick Eject");
    assert(SimplifyLabel("Magnum Magazine","Magazine",true)=="Magnum");
    assert(SimplifyLabel("No Mag","Magazine",true)=="No Mag");
    assert(SimplifyLabel("Quick Eject Mag","Magazine",false)=="Quick Eject Mag");
    assert(SimplifyLabel("Comfort Grip","Grip",true)=="Comfort");
    assert(SimplifyLabel("No Material","Material",true)=="No Material");
    assert(SimplifyLabel("Grip","Grip",true)=="Grip");
    assert(SimplifyLabel("Gripped","Grip",true)=="Gripped");
    assert(SimplifyLabel("Standard Receiver","Receiver",false)=="Standard Receiver");
    assert(SimplifyLabel("Reinforced Barrel Attachment","Barrel Attachments",true)=="Reinforced");
    assert(SimplifyLabel("Improved A+B","A+B",true)=="Improved");
    assert(SimplifyLabel("Über Grip","Grip",true)=="Über");
    EcoMenuCategory cat;cat.label="Sights";
    EcoMenuOption a,b;a.optionIndex=1;a.label="Standard Sight";b.optionIndex=2;b.label="Standard Sights";
    cat.options={a,b};
    assert(DisplayOption(cat,a)==a.label);
    EcoWeaponMenu menu;menu.categories={cat};
    {
        DisplayLabelFrame frame(menu);
        const auto& c=menu.categories.front();
        assert(DisplayOption(c,c.options[0])==a.label);
        assert(DisplayOption(c,c.options[1])==b.label);
        shortenNames=false;
        {DisplayLabelFrame nested(menu);assert(DisplayOption(c,c.options[0])==a.label);}
        shortenNames=true;
        assert(DisplayOption(c,c.options[0])==a.label);
    }
    menu.categories.front().options[1].userHidden=true;
    {
        DisplayLabelFrame frame(menu);
        const auto& c=menu.categories.front();
        assert(DisplayOption(c,c.options[0])=="Standard");
    }
    assert(DensityFactor("compact")<DensityFactor("comfortable"));
    assert(DensityFactor("comfortable")<DensityFactor("spacious"));
    QuickMenuPreferences p;
    p.fusionCustomAppearance=true;p.fusionFont="Example Font";p.customText="#112233";
    p.fusionOwnBackgroundOpacity=true;p.fusionBackgroundOpacity=0;p.fusionOwnForegroundOpacity=true;p.fusionForegroundOpacity=.75;
    p.fusionFontScale=1.6;p.menuDensity="spacious";p.clock.scale=1.25;p.orbit.positionX=.7;
    p.cheatMode=true;p.quickMenuHotkey="A";p.presentation="orbit";
    auto encoded=EncodeProfiles({{"Example \"name\"",p}});
    auto result=DecodeProfiles(encoded);
    assert(result&&result->size()==1&&result->front().name=="Example \"name\"");
    assert(EncodeProfiles(*result)==encoded);
    QuickMenuPreferences loaded;loaded.quickMenuHotkey="B";loaded.cheatMode=false;loaded.presentation="cascade";
    CopyAppearance(loaded,result->front().prefs);
    assert(loaded.fusionFont==p.fusionFont&&loaded.clock.scale==1.25&&loaded.orbit.positionX==.7);
    assert(loaded.quickMenuHotkey=="B"&&!loaded.cheatMode&&loaded.presentation=="cascade");
    assert(!DecodeProfiles(encoded+" trailing"));
    assert(loaded.fusionOwnBackgroundOpacity&&loaded.fusionBackgroundOpacity==0);
    assert(loaded.fusionOwnForegroundOpacity&&loaded.fusionForegroundOpacity==.75);
    assert(DecodeProfiles("2 0"));
    assert(!DecodeProfiles("3 0"));
    // Legacy profiles migrate the previously custom opacity without
    // changing their original colors or layout settings.
    const std::string legacy="1 1 \"Legacy\" 1 \"compact\" 1 1 \"automatic\" 1 0.5 \"#f4faff\" \"#66c4ff\" \"#0b1218\" \"#74e398\""
        " 1 .5 .5 1 .5 .5 1 .5 .5 1 .5 .5 1 .5 .5 1 .5 .5";
    auto migrated=DecodeProfiles(legacy);
    assert(migrated&&migrated->front().prefs.fusionOwnBackgroundOpacity&&
        migrated->front().prefs.fusionBackgroundOpacity==.5&&!migrated->front().prefs.fusionOwnForegroundOpacity);
    assert(!DecodeProfiles("1 25"));
    assert(!DecodeProfiles(EncodeProfiles({{"duplicate",p},{"DUPLICATE",p}})));
    assert(!DecodeProfiles(EncodeProfiles({{"",p}})));
    p.clock.scale=100;
    assert(!DecodeProfiles(EncodeProfiles({{"Bad scale",p}})));
    // Full semi-circle instead of a flattened offset clamp.
    for(float width:{90.0F,180.0F,300.0F}) for(unsigned count:{1,3,7,9,15}) {
        float prior=0;
        for(unsigned i=0;i<count;++i) {
            const auto card=FitOrbitArcCard(width,30,i,count,1);
            const auto mirror=FitOrbitArcCard(width,30,count-i-1,count,1);
            assert(card.x>=0&&card.x+card.width<=width+.01F);
            assert(std::abs(card.x-mirror.x)<.001F&&card.height==30);
            if(i&&i<=count/2&&count%2) assert(card.x>prior);
            prior=card.x;
        }
        if(count>1) assert(FitOrbitArcCard(width,30,count/2,count,1).x-
            FitOrbitArcCard(width,30,0,count,1).x>width*.10F);
    }
}
