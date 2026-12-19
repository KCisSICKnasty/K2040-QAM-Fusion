// Compare the allocation-free overflow search against QA26's exact
// packing arithmetic, order, bisection and scroll decisions.
#include "QuickMenuLayoutPolicy.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace k2040::fusion_qam;

static std::vector<WholeCardPage> OriginalPack(const MeasuredCards& cards,
    float available, float gap, std::size_t& measurements) {
    std::vector<WholeCardPage> lines;
    available=std::max(1.0F,available);
    for(const auto& card:cards) {
        ++measurements;
        const float length=std::clamp(card.length,1.0F,available);
        if(lines.empty()||lines.back().width+gap+length>available+.001F)
            lines.emplace_back();
        auto& line=lines.back();
        line.width+=(line.ids.empty()?0:gap)+length;
        line.ids.push_back(card.id);
    }
    return lines;
}
static ColumnPlan OriginalPlan(const MeasuredCards& cards,float width,float height,
    std::size_t limit,float gap,std::size_t& measurements) {
    height=std::max(1.0F,height);
    limit=std::clamp(limit,std::size_t{1},std::size_t{3});
    float total=0,maxCard=0;
    for(const auto& card:cards) {
        ++measurements;
        total+=card.length+gap;
        maxCard=std::max(maxCard,card.length);
    }
    const float fitHeight=std::max(height,maxCard);
    auto cols=OriginalPack(cards,fitHeight,gap,measurements);
    if(cols.size()>limit) {
        float lo=fitHeight,hi=std::max(lo,total);
        for(unsigned i=0;i<18;++i) {
            const auto mid=(lo+hi)*.5F;
            if(OriginalPack(cards,mid,gap,measurements).size()>limit) lo=mid;
            else hi=mid;
        }
        cols=OriginalPack(cards,hi+.01F,gap,measurements);
    }
    float h=0;
    for(const auto& col:cols) h=std::max(h,col.width);
    return {std::move(cols),h,width,h>height+.01F};
}
static void Same(const std::vector<WholeCardPage>& a,const std::vector<WholeCardPage>& b) {
    assert(a.size()==b.size());
    for(std::size_t i=0;i<a.size();++i) {
        assert(a[i].ids==b[i].ids);
        assert(a[i].width==b[i].width);
    }
}
int main() {
    std::mt19937 rng(29204);
    std::size_t checked=0;
    // Include empty, one-card, duplicate/sparse IDs, boundary tolerances,
    // oversized labels, all 1/2/3-column limits and fractional font sizes.
    for(std::size_t run=0;run<2500;++run) {
        MeasuredCards cards;
        const auto count=run%83;
        for(std::size_t i=0;i<count;++i)
            cards.push_back({static_cast<std::uint32_t>((i%17)*91+3),
                static_cast<float>(rng()%401)*.375F});
        const float height=static_cast<float>(rng()%1001)*.25F;
        const float gap=static_cast<float>(rng()%19)*.125F;
        const auto limit=run%5;
        std::size_t calls=0;
        const auto old=OriginalPlan(cards,123.5F,height,limit,gap,calls);
        const auto now=PlanMeasuredColumns(cards,123.5F,height,limit,gap);
        Same(old.columns,now.columns);
        assert(old.contentHeight==now.contentHeight && old.cardWidth==now.cardWidth && old.scroll==now.scroll);
        const auto packed=PackMeasuredCardLines(cards,height,gap);
        Same(OriginalPack(cards,height,gap,calls),packed);
        assert(CountCardLines(cards,height,gap)==packed.size());
        ++checked;
    }
    RowIds ids;
    MeasuredCards cards;
    for(std::uint32_t i=0;i<120;++i) {
        ids.push_back(13+i*29);
        cards.push_back({ids.back(),28.0F+static_cast<float>(i%4)});
    }
    std::size_t oldCalls=0,newCalls=0;
    const auto old=OriginalPlan(cards,160,90,3,3,oldCalls);
    const auto measured=MeasureCards(ids,[&](std::uint32_t id){
        ++newCalls;return cards[(id-13)/29].length;
    });
    const auto now=PlanMeasuredColumns(measured,160,90,3,3);
    Same(old.columns,now.columns);
    assert(old.scroll && now.scroll && now.columns.size()==3);
    assert(newCalls==ids.size() && oldCalls==21*ids.size());
    std::cout << checked << " exact layout comparisons; overflow measurements "
              << oldCalls << " -> " << newCalls << '\n';
}
