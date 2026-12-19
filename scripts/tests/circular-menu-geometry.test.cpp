#include "CircularMenuGeometry.h"
#include <cassert>
#include <set>
using namespace k2040::fusion_qam;
int main() {
    RowIds ids;
    for (unsigned i=0;i<37;++i) ids.push_back(101+i*13);
    for (auto mode:{Presentation::Radial,Presentation::Hybrid,Presentation::Orbit,Presentation::Clock}) {
        for (auto id:ids) {
            auto cat=CategoryWheel(mode,ids,id);
            assert(cat.size()==(mode==Presentation::Hybrid?7:8));
            std::set<unsigned> unique;
            for (auto s:cat) {
                assert(unique.insert(s.id).second);
                auto center=Polar(s.node?s.inner:(s.inner+s.outer)/2,s.center);
                assert(Hit(cat,center)==s.id);
                assert(!Contains(s,{0,0}));
                assert(!Contains(s,{1.01F,0}));
                for (auto other:cat) if(other.id!=s.id) assert(!Contains(other,center));
            }
            assert(unique.contains(id));
            if (mode==Presentation::Radial||mode==Presentation::Clock) {
                float parent=0;
                for(auto s:cat) if(s.id==id) parent=s.center;
                auto opt=MeasuredFanWheel(ids,id,parent,.84F,[](auto,float){return 12.0F;},mode==Presentation::Clock?.38F:.45F);
                assert(opt.size()>6 && opt.size()<=ids.size());
                bool seen=false;
                for(auto s:opt) {
                    auto center=Polar((s.inner+s.outer)/2,s.center);
                    assert(Hit(opt,center)==s.id && !Hit(cat,center));
                    if(s.id==id) {
                        seen=true;
                        assert(AngularDistance(s.center,parent)<.001F);
                    }
                }
                assert(seen);
            }
        }
        assert(CategoryWheel(mode,{},{}).empty());
        assert(MeasuredFanWheel({}, {},0,.84F,[](auto,float){return 12.0F;}).empty());
    }
    std::optional<std::uint32_t> cursor=ids.front();
    assert(StepWrapped(ids,cursor,-1)&&cursor==ids.back());
    assert(StepWrapped(ids,cursor,1)&&cursor==ids.front());
    std::set<unsigned> seen;
    for(unsigned n=1;n<10;++n) {
        RowIds small(ids.begin(),ids.begin()+n);
        for(auto id:small) {
            auto rail=RailWindow(small,id);
            assert(rail[rail.size()/2]==id);
            assert(std::set<unsigned>(rail.begin(),rail.end()).size()==rail.size());
        }
    }
    assert(!StepWrapped({},cursor,1));
    auto mixed=MeasuredFanWheel(ids,ids[15],73.0F,.84F,[&](auto id,float){return id%2?12.0F:19.0F;});
    assert(mixed.size()>7 && mixed.size()<=ids.size());
    assert(mixed.front().id==ids[15] && mixed.front().center==73.0F);
    for(auto a:mixed) for(auto b:mixed) if(a.id!=b.id)
        assert(AngularDistance(a.center,b.center)>=(a.sweep+b.sweep)*.5F+.20F);
    for(float angle:{-135.0F,-90.0F,-45.0F,45.0F,90.0F,135.0F}) {
        const float dir=ArcDirection(angle);
        const auto left=ArcTextPoint(100,angle,dir,-12,0);
        const auto right=ArcTextPoint(100,angle,dir,12,0);
        assert(std::abs(std::hypot(left.x,left.y)-100)<.01F);
        assert(std::abs(std::hypot(right.x,right.y)-100)<.01F);
        assert(right.x>left.x);
        const auto top=ArcTextPoint(100,angle,dir,0,-5);
        assert(std::abs(std::hypot(top.x,top.y)-(100+dir*5))<.01F);
    }
    assert(ArcLabelWidth(80,45,12)>40);
    assert(ArcLabelWidth(80,0,12)==0);
    // Actual measured spans, not a six-entry limit: pack a full turn.
    RowIds fifteen(ids.begin(),ids.begin()+15);
    auto wheel=MeasuredFanWheel(fifteen,fifteen[7],-135,.84F,[](auto id,float){return id%2?18.0F:23.0F;},.45F);
    assert(wheel.size()==15);
    for(auto a:wheel) {
        assert(Hit(wheel,Polar((a.inner+a.outer)*.5F,a.center))==a.id);
        for(auto b:wheel) if(a.id!=b.id)
            assert(AngularDistance(a.center,b.center)>=(a.sweep+b.sweep)*.5F-.001F);
    }
    std::vector<RadialPage> packed;
    for(std::size_t i=0;i<ids.size();i+=8) {
        RadialPage page;
        page.ids.assign(ids.begin()+i,ids.begin()+std::min(i+8,ids.size()));
        page.slices=MeasuredFanWheel(page.ids,page.ids[page.ids.size()/2],0,.84F,[](auto,float){return 41.0F;},.45F);
        packed.push_back(std::move(page));
    }
    assert(packed.size()==5);
    seen.clear();
    for(auto& page:packed) for(auto id:page.ids) assert(seen.insert(id).second);
    assert(seen.size()==ids.size());
    cursor=ids.front();
    for(std::size_t i=0;i<packed.size();++i) {
        assert(RadialPageIndex(packed,cursor)==i);
        assert(StepRadialPage(packed,cursor,1));
    }
    assert(cursor==ids.front());
    assert(StepRadialPage(packed,cursor,-1)&&cursor==packed.back().ids.front());
    for(float a=-720;a<=720;a+=1) assert(std::abs(DiagonalRotation(a))<=60);
    // Clock restores the original spoke axis, not the sinusoidal
    // approximation. Upright normalization is the only reversal.
    for(float a=-720;a<=720;a+=.25F) {
        const float rotation=ClockLabelRotation(a);
        assert(std::abs(rotation)<=90.001F);
        assert(std::abs(std::remainder(rotation-a,180.0F))<.001F);
    }
    assert(ClockLabelRotation(0)==0&&ClockLabelRotation(180)==0);
    assert(std::abs(ClockLabelRotation(90))==90&&std::abs(ClockLabelRotation(270))==90);
    assert(ClockLabelRotation(45)==45&&ClockLabelRotation(135)==-45);
    for(auto id:ids) {
        const auto radial=CategoryWheel(Presentation::Radial,ids,id);
        const auto clock=CategoryWheel(Presentation::Clock,ids,id);
        assert(radial.size()==clock.size());
        for(std::size_t n=0;n<radial.size();++n) {
            assert(radial[n].id==clock[n].id&&radial[n].inner==clock[n].inner&&
                radial[n].outer==clock[n].outer&&radial[n].center==clock[n].center&&radial[n].sweep==clock[n].sweep);
        }
    }
    // A genuinely curved baseline: every point has identical radius,
    // the center is not collinear with its two ends.
    for(float a:{-135.0F,-45.0F,45.0F,135.0F}) {
        const auto dir=ArcDirection(a);
        const auto l=ArcTextPoint(100,a,dir,-30,0),m=ArcTextPoint(100,a,dir,0,0),r=ArcTextPoint(100,a,dir,30,0);
        assert(std::abs(std::hypot(m.x-(l.x+r.x)*.5F,m.y-(l.y+r.y)*.5F)-100*(1-std::cos(.3F)))<.001F);
    }
    assert(ClockOuterRadius(40,320)<ClockOuterRadius(120,320));
    assert(ClockOuterRadius(40,320)<.60F);
}
