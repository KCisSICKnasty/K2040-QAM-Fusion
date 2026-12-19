#pragma once
#include "QuickMenuCard.h"

namespace k2040::fusion_qam {
    struct FittedWheelLabel {
        std::uint32_t id{};
        std::vector<std::string> lines;
        float size{};
        LabelBox box{}; // actual font measurement plus density-aware margin
    };
    inline float WheelTextWidth(const std::string& value,float size) {
        return ImGui::GetFont()->CalcTextSizeA(size,FLT_MAX,0,value.c_str()).x;
    }
    inline LabelBounds ArcLabelBounds(const FittedWheelLabel& label,float mid) {
        const float margin=std::max(0.0F,(label.box.height-label.size*label.lines.size())*.5F);
        LabelBounds result{mid-label.box.height*.5F,mid+label.box.height*.5F,0};
        for(std::size_t n=0;n<label.lines.size();++n) {
            const float offset=(static_cast<float>(n)-(label.lines.size()-1)*.5F)*label.size;
            const float baseline=std::max(1.0F,mid-std::abs(offset)-margin);
            const float half=(WheelTextWidth(label.lines[n],label.size)*.5F+margin)/baseline*180.0F/Pi;
            result.halfSweep=std::max(result.halfSweep,half);
        }
        return result;
    }
    inline FittedWheelLabel CompactWheelLabel(std::uint32_t id,const std::string& name,
        float radius,Presentation mode) {
        const float depth=std::max(1.0F,radius*(mode==Presentation::Clock?.49F:.39F));
        const float base=std::min(ImGui::GetFontSize(),depth*.40F);
        const float margin=std::min(3.0F*CardUnit()*densityFactor,depth*.08F);
        const auto candidate=[&](std::vector<std::string> lines,float size) {
            float width=0;
            for(const auto& line:lines) width=std::max(width,WheelTextWidth(line,size));
            const float height=static_cast<float>(lines.size())*size;
            return FittedWheelLabel{id,std::move(lines),size,{width+2*margin,height+2*margin}};
        };
        const auto diagonal=[](const FittedWheelLabel& label) {
            return std::hypot(label.box.width,label.box.height);
        };
        const bool clock=mode==Presentation::Clock;
        // Curved labels consume angular length, not rectangular
        // diagonal depth. Clock labels run along the radial spoke.
        const auto fits=[&](const FittedWheelLabel& label) {
            if(clock) return diagonal(label)<=depth;
            return label.box.height<=depth &&
                ArcLabelBounds(label,radius*.645F).halfSweep<=70.0F;
        };
        const auto scoreOf=[&](const FittedWheelLabel& label) {
            return clock?diagonal(label):ArcLabelBounds(label,radius*.645F).halfSweep;
        };
        const float minimum=std::min(base,std::max(7.0F,base*.67F));
        for(float size=base;size>=minimum-.001F;size-=.5F) {
            auto best=candidate({name},size);
            float score=fits(best)?scoreOf(best):FLT_MAX;
            // Keep short Clock labels as a single spoke-aligned line.
            // Wrap long labels to reduce the required outer depth.
            if(clock&&fits(best)&&best.box.width<=depth*.65F) return best;
            for(std::size_t n=1;n+1<name.size();++n) if(name[n]==' ') {
                auto split=candidate({name.substr(0,n),name.substr(n+1)},size);
                const auto d=scoreOf(split)*1.12F;
                if(fits(split)&&d<score) {score=d;best=std::move(split);}
                if(!clock) for(std::size_t k=n+2;k+1<name.size();++k) if(name[k]==' ') {
                    auto three=candidate({name.substr(0,n),name.substr(n+1,k-n-1),name.substr(k+1)},size);
                    const auto cost=scoreOf(three)*1.20F;
                    if(fits(three)&&cost<score) {score=cost;best=std::move(three);}
                }
            }
            if(score<FLT_MAX) return best;
        }
        // Only exceptionally long unbreakable text or extreme scale
        // settings reach this fallback. Preserve UTF-8 and full tooltip.
        auto shortName=name;
        while(!shortName.empty()) {
            auto trial=candidate({shortName+"..."},minimum);
            if(fits(trial)) return trial;
            auto n=shortName.size()-1;
            while(n&&(static_cast<unsigned char>(shortName[n])&0xc0)==0x80) --n;
            shortName.resize(n);
        }
        auto empty=candidate({""},minimum);
        empty.box={std::min(empty.box.width,depth*.5F),std::min(empty.box.height,depth*.5F)};
        return empty;
    }
    inline std::vector<FittedWheelLabel> MeasureWheelLabels(const EcoMenuCategory& category,
        float radius,Presentation mode) {
        std::vector<FittedWheelLabel> labels;
        for(const auto& option:category.options) if(Visible(option))
            labels.push_back(CompactWheelLabel(option.optionIndex,DisplayOption(category,option),radius,mode));
        return labels;
    }
    inline const FittedWheelLabel* FindWheelLabel(const std::vector<FittedWheelLabel>& labels,std::uint32_t id) {
        const auto it=std::find_if(labels.begin(),labels.end(),[&](const auto& label){return label.id==id;});
        return it==labels.end()?nullptr:&*it;
    }
    inline std::vector<RadialPage> RadialPages(const std::vector<FittedWheelLabel>& labels,
        float radius,float anchor) {
        RowIds ids;
        for(const auto& label:labels) ids.push_back(label.id);
        const float mid=radius*(.45F+.84F)*.5F;
        const auto span=[&](auto id,float) {
            const auto* label=FindWheelLabel(labels,id);
            return 2*ArcLabelBounds(*label,mid).halfSweep+1.0F;
        };
        std::vector<RadialPage> pages;
        // Eight degrees is the minimum measured hit target, hence a
        // physical upper bound of 43 entries per page. Try the largest
        // contiguous group first using the actual angle of each label.
        for(std::size_t start=0;start<ids.size();) {
            for(std::size_t count=std::min<std::size_t>(43,ids.size()-start);count>0;--count) {
                RowIds group(ids.begin()+start,ids.begin()+start+count);
                auto wheel=MeasuredFanWheel(group,group[count/2],anchor,.84F,span,.45F);
                if(wheel.size()!=count) continue;
                RadialPage page;
                page.ids=std::move(group);
                page.slices=std::move(wheel);
                pages.push_back(std::move(page));
                start+=count;
                break;
            }
        }
        return pages;
    }
    inline std::vector<RadialPage> MeasuredRadialPages(const EcoMenuCategory& category,float radius,float anchor) {
        return RadialPages(MeasureWheelLabels(category,radius,Presentation::Radial),radius,anchor);
    }
    inline std::vector<WheelSlice> ClockLayout(const std::vector<FittedWheelLabel>& labels,
        float radius,std::optional<std::uint32_t> selected,float anchor) {
        RowIds ids;
        float diagonal=0;
        for(const auto& label:labels) {
            ids.push_back(label.id);
            diagonal=std::max(diagonal,std::hypot(label.box.width,label.box.height));
        }
        const float compact=ClockOuterRadius(diagonal,radius);
        std::vector<WheelSlice> best;
        // Prefer the smallest ring that shows all attachments. If the
        // angle budget is exhausted, progressively extend the radius
        // rather than shrink the text or unnecessarily hide an option.
        for(float outer=compact;;outer=std::min(.94F,outer+.025F)) {
            const float mid=radius*(.45F+outer)*.5F;
            auto slices=MeasuredFanWheel(ids,selected,anchor,outer,[&](auto id,float angle) {
                const auto* label=FindWheelLabel(labels,id);
                const auto bounds=MeasureLabelBounds(mid,angle,ClockLabelRotation(angle),label->box);
                return 2*bounds.halfSweep+1.0F;
            });
            if(slices.size()>best.size()) best=std::move(slices);
            if(best.size()==ids.size()||outer>=.94F) break;
        }
        return best;
    }
    inline std::vector<WheelSlice> MeasuredClockLayout(const EcoMenuCategory& category,float radius,
        std::optional<std::uint32_t> selected,float anchor) {
        return ClockLayout(MeasureWheelLabels(category,radius,Presentation::Clock),radius,selected,anchor);
    }
    struct WheelPlanKey {
        Presentation mode{};
        std::string category;
        std::vector<std::pair<std::uint32_t,std::string>> names;
        ImFont* font{};
        float size{},radius{},density{},anchor{};
        bool simplify{};
        std::optional<std::uint32_t> clockSelection;
        bool operator==(const WheelPlanKey&) const = default;
    };
    struct WheelPlan {
        WheelPlanKey key;
        std::vector<FittedWheelLabel> labels;
        std::vector<RadialPage> pages;
        std::vector<WheelSlice> clock;
    };
    inline const WheelPlan& CachedWheelPlan(const EcoMenuCategory& category,float radius,
        Presentation mode,float anchor,std::optional<std::uint32_t> selected) {
        WheelPlanKey key;
        key.mode=mode;key.category=category.label;
        key.font=ImGui::GetFont();key.size=ImGui::GetFontSize();
        key.radius=radius;key.density=densityFactor;key.anchor=anchor;
        key.simplify=shortenNames;
        if(mode==Presentation::Clock) key.clockSelection=selected;
        for(const auto& option:category.options) if(Visible(option))
            key.names.emplace_back(option.optionIndex,option.label);
        static thread_local std::optional<WheelPlan> cache;
        if(!cache||cache->key!=key) {
            WheelPlan plan;
            plan.key=std::move(key);
            plan.labels=MeasureWheelLabels(category,radius,mode);
            if(mode==Presentation::Clock)
                plan.clock=ClockLayout(plan.labels,radius,selected,anchor);
            else plan.pages=RadialPages(plan.labels,radius,anchor);
            cache=std::move(plan);
        }
        return *cache;
    }

}
