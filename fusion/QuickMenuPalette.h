#pragma once
#include <imgui.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <optional>
namespace k2040::fusion_qam {
    // Provided by the resolved Fusion appearance each frame.
    struct MenuPalette {
        ImU32 panel{}, edge{}, text{}, muted{}, accent{}, selection{}, selectionText{}, installed{}, installedFill{};
    };
    inline MenuPalette palette{};
    using CardFramePainter=void(*)(ImDrawList*,ImVec2,ImVec2,ImU32,ImU32,bool);
    inline CardFramePainter nativeCardFrame=nullptr;
    inline ImU32 InkBlend(ImU32 base, ImU32 ink, float amount) {
        auto a=ImGui::ColorConvertU32ToFloat4(base);
        auto b=ImGui::ColorConvertU32ToFloat4(ink);
        a.x+=(b.x-a.x)*amount; a.y+=(b.y-a.y)*amount; a.z+=(b.z-a.z)*amount;
        return ImGui::ColorConvertFloat4ToU32(a);
    }
    inline float Luminance(ImU32 c) {
        const auto v=ImGui::ColorConvertU32ToFloat4(c);
        const auto linear=[](float x){return x<=.04045F?x/12.92F:std::pow((x+.055F)/1.055F,2.4F);};
        return .2126F*linear(v.x)+.7152F*linear(v.y)+.0722F*linear(v.z);
    }
    inline float Contrast(ImU32 a,ImU32 b) {
        const auto x=Luminance(a),y=Luminance(b);
        return (std::max(x,y)+.05F)/(std::min(x,y)+.05F);
    }
    inline float ColorDistance(ImU32 a,ImU32 b) {
        const auto x=ImGui::ColorConvertU32ToFloat4(a),y=ImGui::ColorConvertU32ToFloat4(b);
        return std::sqrt((x.x-y.x)*(x.x-y.x)+(x.y-y.y)*(x.y-y.y)+(x.z-y.z)*(x.z-y.z));
    }
    inline ImU32 InstalledContrast(const MenuPalette& p) {
        const std::array candidates{p.installed,IM_COL32(255,204,82,255),IM_COL32(105,220,255,255),
            IM_COL32(235,156,255,255),IM_COL32(255,150,113,255),IM_COL32(122,238,140,255),
            IM_COL32(87,58,163,255),IM_COL32(0,83,114,255),IM_COL32(111,47,0,255),
            IM_COL32(32,32,32,255),IM_COL32(248,248,248,255)};
        float best=-1.0F; ImU32 result=p.installed;
        for(auto c:candidates) {
            const auto background=InkBlend(p.panel,c,.13F);
            const float distance=std::min(ColorDistance(c,p.text),ColorDistance(c,p.accent));
            const float contrast=Contrast(c,background);
            const float score=(contrast>=4.5F?4.0F:contrast*.55F)+distance*2.0F+
                std::min(contrast,7.0F)*.15F+(c==p.installed?.15F:0.0F);
            if(score>best) {best=score;result=c;}
        }
        return result;
    }
    inline ImU32 WithOpacity(ImU32 c,float alpha) {
        return (c&~IM_COL32_A_MASK)|(static_cast<ImU32>(std::clamp(alpha,0.0F,1.0F)*255+.5F)<<IM_COL32_A_SHIFT);
    }
    inline MenuPalette ResolveOpacity(MenuPalette p,float background,std::optional<float> foreground) {
        // Every fill shares the same alpha, including highlights and
        // installed tint. Foreground colors remain independently opaque.
        p.panel=WithOpacity(p.panel,background);
        p.selection=WithOpacity(p.selection,background);
        p.installedFill=WithOpacity(p.installedFill,background);
        if(foreground) {
            for(auto* c:{&p.edge,&p.text,&p.muted,&p.accent,&p.selectionText,&p.installed})
                *c=WithOpacity(*c,*foreground);
        }
        return p;
    }
    inline void SetMenuPalette(MenuPalette value) { palette=value; }
    inline ImU32 MenuFill(bool selected,bool installed) {
        return installed?palette.installedFill:selected?palette.selection:palette.panel;
    }
    inline ImU32 MenuInk(bool selected,bool installed,bool available) {
        return installed?palette.installed:!available?palette.muted:selected?palette.selectionText:palette.text;
    }
    inline ImU32 MenuEdge(bool selected,bool installed) {
        return installed?palette.installed:selected?palette.accent:palette.edge;
    }
}
