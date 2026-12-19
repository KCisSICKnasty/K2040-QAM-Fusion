#pragma once
#include "QuickMenuLayoutPolicy.h"
#include <cmath>
#include <numbers>

namespace k2040::fusion_qam {
    struct WheelPoint { float x{}, y{}; };
    struct WheelSlice {
        std::uint32_t id{};
        float inner{}, outer{}, center{}, sweep{};
        bool node{};
    };
    constexpr float Pi = std::numbers::pi_v<float>;
    inline WheelPoint Polar(float radius, float degrees) {
        const auto angle = degrees * Pi / 180.0F;
        return {radius * std::cos(angle), radius * std::sin(angle)};
    }
    // Map a horizontal text run onto a circle, keeping the lower
    // half readable left-to-right instead of upside down.
    inline float ArcDirection(float angle) {
        return std::sin(angle*Pi/180.0F)>0 ? -1.0F : 1.0F;
    }
    inline WheelPoint ArcTextPoint(float radius,float angle,float direction,float x,float y) {
        return Polar(radius-direction*y,angle+direction*x/radius*180.0F/Pi);
    }
    inline float ArcLabelWidth(float inner,float sweep,float fontHeight) {
        return std::max(0.0F,inner*(sweep-2.0F)*Pi/180.0F-fontHeight*.5F);
    }
    inline float AngularDistance(float a, float b) {
        return std::abs(std::remainder(a-b, 360.0F));
    }
    inline bool Contains(const WheelSlice& s, WheelPoint point) {
        if (s.node) {
            const auto center = Polar(s.inner, s.center);
            return std::hypot(point.x-center.x, point.y-center.y) < s.outer;
        }
        const float radius = std::hypot(point.x,point.y);
        if (radius < s.inner || radius >= s.outer) return false;
        const float angle = std::atan2(point.y,point.x)*180.0F/Pi;
        return AngularDistance(angle,s.center) < s.sweep*.5F;
    }
    inline std::optional<std::uint32_t> Hit(const std::vector<WheelSlice>& slices, WheelPoint point) {
        for (const auto& slice : slices) if (Contains(slice,point)) return slice.id;
        return std::nullopt;
    }
    inline RowIds CenteredWindow(const RowIds& ids, std::optional<std::uint32_t> selected,
        std::size_t limit) {
        if (ids.empty() || !limit) return {};
        if (ids.size() <= limit) return ids;
        const auto index = RowIndex(ids,selected).value_or(0);
        const auto start = (index+ids.size()-limit/2)%ids.size();
        RowIds result;
        for (std::size_t i=0;i<limit;++i) result.push_back(ids[(start+i)%ids.size()]);
        return result;
    }
    inline RowIds RailWindow(const RowIds& ids,std::optional<std::uint32_t> selected,std::size_t limit=5) {
        if (ids.empty()||!limit) return {};
        const auto count=std::min(ids.size(),limit);
        const auto index=RowIndex(ids,selected).value_or(0);
        const auto start=(index+ids.size()-count/2)%ids.size();
        RowIds result;
        for (std::size_t i=0;i<count;++i) result.push_back(ids[(start+i)%ids.size()]);
        return result;
    }
    inline bool StepWrapped(const RowIds& ids, std::optional<std::uint32_t>& selected, int delta) {
        if (ids.size()<2 || !delta) return false;
        ResolveRowCursor(ids,selected);
        const auto index = *RowIndex(ids,selected);
        const auto n = static_cast<std::int64_t>(ids.size());
        const auto next = (static_cast<std::int64_t>(index)+delta%n+n)%n;
        selected=ids[static_cast<std::size_t>(next)];
        return static_cast<std::size_t>(next)!=index;
    }
    inline std::vector<WheelSlice> CategoryWheel(Presentation mode, const RowIds& ids,
        std::optional<std::uint32_t> selected) {
        const bool hybrid=mode==Presentation::Hybrid;
        const bool orbit=mode==Presentation::Orbit;
        auto visible=CenteredWindow(ids,selected,hybrid?7:8);
        std::vector<WheelSlice> result;
        if (visible.empty()) return result;
        const float span=hybrid?166.0F:360.0F;
        const float step=span/static_cast<float>(visible.size());
        const float start=hybrid?97.0F:-90.0F;
        for (std::size_t i=0;i<visible.size();++i) {
            if (orbit) {
                result.push_back({visible[i],.79F,.20F,start+step*static_cast<float>(i),0,true});
            } else {
                const float inner=hybrid?.39F:.23F;
                const float outer=hybrid?.78F:.42F;
                result.push_back({visible[i],inner,outer,
                    start+step*(static_cast<float>(i)+.5F),step-.24F,false});
            }
        }
        return result;
    }
    // Clock follows the original Prisma spoke axis. Normalization keeps
    // the baseline readable: horizontal at left/right, vertical at
    // top/bottom, and the actual diagonal everywhere between.
    inline float ClockLabelRotation(float angle) {
        return std::remainder(angle,180.0F);
    }
    struct LabelBox { float width{},height{}; };
    struct LabelBounds { float minRadius{},maxRadius{},halfSweep{}; };
    // Bound all four corners of the measured, padded text rectangle.
    // The minimum radial projection is conservative for its entire
    // interior; corner maxima bound both the outer circle and wedge.
    inline LabelBounds MeasureLabelBounds(float mid,float angle,float rotation,LabelBox box) {
        const float delta=(rotation-angle)*Pi/180.0F;
        const float c=std::cos(delta),s=std::sin(delta);
        LabelBounds b{mid,mid,0};
        for(float x:{-box.width*.5F,box.width*.5F}) for(float y:{-box.height*.5F,box.height*.5F}) {
            const float r=mid+c*x-s*y,t=s*x+c*y;
            b.minRadius=std::min(b.minRadius,r);
            b.maxRadius=std::max(b.maxRadius,std::hypot(r,t));
            b.halfSweep=std::max(b.halfSweep,std::abs(std::atan2(t,r))*180.0F/Pi);
        }
        return b;
    }
    inline float ClockOuterRadius(float maxDiagonal,float radius) {
        return std::clamp(.45F+maxDiagonal/std::max(1.0F,radius),.50F,.94F);
    }
    // The curved glyph transform uses one baseline radius per line.
    // This conservative bound includes padding on both radial edges
    // and covers every possible reading direction.
    inline LabelBounds MeasureArcBounds(float mid,LabelBox box) {
        const float inner=std::max(1.0F,mid-box.height*.5F);
        return {mid-box.height*.5F,mid+box.height*.5F,
            box.width*.5F/inner*180.0F/Pi};
    }
    // Allocate the smallest measured slice that can fit next to the
    // preceding boundary. Angle and width are solved together.
    template<class RequiredSpan>
    std::vector<WheelSlice> MeasuredFanWheel(const RowIds& ids,
        std::optional<std::uint32_t> selected,float anchor,float outer,RequiredSpan requiredSpan,float inner=.45F) {
        if(ids.empty()) return {};
        constexpr float gap=.35F;
        const auto center=RowIndex(ids,selected).value_or(0);
        const auto need=[&](auto id,float angle) {
            return std::clamp(requiredSpan(id,angle),8.0F,359.0F-gap);
        };
        const float initial=need(ids[center],anchor);
        float left=initial*.5F,right=left,occupied=initial;
        std::size_t l=0,r=0;
        std::vector<WheelSlice> result{{ids[center],inner,outer,anchor,initial,false}};
        while(result.size()<ids.size()) {
            bool added=false;
            for(int direction:{left<=right?-1:1,left<=right?1:-1}) {
                const auto i=direction<0?(center+ids.size()-(l+1)%ids.size())%ids.size():
                    (center+r+1)%ids.size();
                if(std::any_of(result.begin(),result.end(),[&](const auto& s){return s.id==ids[i];})) continue;
                const float edge=direction<0?anchor-left:anchor+right;
                const float maxHalf=(360.0F-occupied-2*gap)*.5F;
                for(float half=4;half<=maxHalf+.001F;half+=.25F) {
                    const float angle=edge+direction*(gap+half);
                    if(2*half+.001F<need(ids[i],angle)) continue;
                    result.push_back({ids[i],inner,outer,angle,2*half,false});
                    occupied+=2*half+gap;
                    if(direction<0) {++l;left+=2*half+gap;} else {++r;right+=2*half+gap;}
                    added=true;
                    break;
                }
                if(added) break;
            }
            if(!added) break;
        }
        return result;
    }
    // Spoke alignment for the left-only Hybrid category arc.
    inline float DiagonalRotation(float angle) {
        return std::clamp(std::remainder(angle,180.0F),-60.0F,60.0F);
    }
    struct RadialPage { RowIds ids; std::vector<WheelSlice> slices; };
    inline std::size_t RadialPageIndex(const std::vector<RadialPage>& pages,std::optional<std::uint32_t> id) {
        for(std::size_t i=0;i<pages.size();++i)
            if(RowIndex(pages[i].ids,id)) return i;
        return 0;
    }
    inline bool StepRadialPage(const std::vector<RadialPage>& pages,std::optional<std::uint32_t>& id,int direction) {
        if(pages.size()<2||!direction) return false;
        const auto i=RadialPageIndex(pages,id);
        const auto next=(i+pages.size()+(direction>0?1:pages.size()-1))%pages.size();
        id=pages[next].ids.front();
        return true;
    }
}
