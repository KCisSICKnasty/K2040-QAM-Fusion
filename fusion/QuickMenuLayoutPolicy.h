#pragma once
#include "RuntimeState.h"

#include <algorithm>
#include <optional>
#include <string_view>

namespace k2040::fusion_qam {
    enum class Presentation { Cascade, Horizontal, Radial, Hybrid, Orbit, Clock };
    constexpr Presentation ParsePresentation(std::string_view value) {
        if (value == "horizontal") return Presentation::Horizontal;
        if (value == "radial") return Presentation::Radial;
        if (value == "hybrid") return Presentation::Hybrid;
        if (value == "orbit") return Presentation::Orbit;
        if (value == "clock") return Presentation::Clock;
        return Presentation::Cascade;
    }
    constexpr const char* PresentationName(Presentation value) {
        switch (value) {
        case Presentation::Horizontal: return "horizontal";
        case Presentation::Radial: return "radial";
        case Presentation::Hybrid: return "hybrid";
        case Presentation::Orbit: return "orbit";
        case Presentation::Clock: return "clock";
        default: return "cascade";
        }
    }
    constexpr const char* PresentationLabel(Presentation value) {
        switch (value) {
        case Presentation::Horizontal: return "Horizontal Bar";
        case Presentation::Radial: return "Radial";
        case Presentation::Hybrid: return "Compact Hybrid";
        case Presentation::Orbit: return "Orbit";
        case Presentation::Clock: return "Clock";
        default: return "Cascade";
        }
    }
    constexpr bool Ported(Presentation value) {
        return value >= Presentation::Cascade && value <= Presentation::Clock;
    }
    inline bool Visible(const EcoMenuOption& option) {
        return option.isVisible && !option.userHidden;
    }
    inline bool Visible(const EcoMenuCategory& category) {
        return !category.userHidden && category.hasVisibleOptions &&
            std::any_of(category.options.begin(), category.options.end(),
                [](const auto& option) { return Visible(option); });
    }
    inline bool Installed(const EcoMenuOption& option) {
        return option.isInstalled || option.isDefaultApplied;
    }
    inline bool Actionable(const EcoMenuOption& option) {
        return Visible(option) && !Installed(option) &&
            option.isSelectable && option.isStructurallyValid;
    }
    // Category IDs come from the authoritative snapshot, not UI row order.
    // Preserve the choice across a successful mutation/rebuilt menu, but
    // select the first remaining category if the old one disappeared.
    inline const EcoMenuCategory* ResolveCategory(const EcoWeaponMenu& menu,
        std::optional<std::uint32_t>& selected) {
        const EcoMenuCategory* first = nullptr;
        for (const auto& category : menu.categories) {
            if (!Visible(category)) continue;
            if (!first) first = &category;
            if (selected && category.categoryIndex == *selected) return &category;
        }
        selected = first ? std::optional{first->categoryIndex} : std::nullopt;
        return first;
    }
    // Horizontal navigation is an item cursor, independent of pixel overflow.
    using RowIds = std::vector<std::uint32_t>;
    inline std::optional<std::size_t> RowIndex(const RowIds& ids,
        std::optional<std::uint32_t> selected) {
        if (!selected) return std::nullopt;
        const auto it = std::find(ids.begin(), ids.end(), *selected);
        if (it == ids.end()) return std::nullopt;
        return static_cast<std::size_t>(it - ids.begin());
    }
    inline void ResolveRowCursor(const RowIds& ids, std::optional<std::uint32_t>& selected,
        std::optional<std::uint32_t> preferred = std::nullopt) {
        if (RowIndex(ids, selected)) return;
        selected = RowIndex(ids, preferred) ? preferred :
            ids.empty() ? std::nullopt : std::optional{ids.front()};
    }
    inline bool CanStepRow(const RowIds& ids, std::optional<std::uint32_t> selected,
        int direction) {
        const auto index = RowIndex(ids, selected);
        return index && (direction == -1 ? *index > 0 :
            direction == 1 && *index + 1 < ids.size());
    }
    inline bool StepRow(const RowIds& ids, std::optional<std::uint32_t>& selected,
        int direction) {
        const auto index = RowIndex(ids, selected);
        if(!index || (direction==-1 ? *index==0 : direction!=1 || *index+1>=ids.size())) return false;
        selected = ids[direction < 0 ? *index - 1 : *index + 1];
        return true;
    }
    struct WholeCardPage { RowIds ids; float width{}; };
    struct MeasuredCard { std::uint32_t id{}; float length{}; };
    using MeasuredCards = std::vector<MeasuredCard>;

    // Measurements depend on the current font and layout, not on the
    // packing limit. Collect once per plan; never cache across frames.
    template<class Measure>
    MeasuredCards MeasureCards(const RowIds& ids, Measure measure) {
        MeasuredCards cards;
        cards.reserve(ids.size());
        for (auto id : ids) cards.push_back({id, measure(id)});
        return cards;
    }

    // One packing rule for the count-only search and actual row output.
    // Keep the original accumulation order and tolerance exactly.
    template<class Visit>
    std::size_t WalkPackedCards(const MeasuredCards& cards, float available,
        float gap, Visit visit) {
        available = std::max(1.0F, available);
        float width = 0;
        std::size_t lines = 0;
        for (const auto& card : cards) {
            const float length = std::clamp(card.length, 1.0F, available);
            const bool start = !lines || width + gap + length > available + .001F;
            if (start) {
                ++lines;
                width = 0;
            }
            width += (start ? 0 : gap) + length;
            visit(card.id, start, width);
        }
        return lines;
    }
    inline std::size_t CountCardLines(const MeasuredCards& cards, float available, float gap) {
        return WalkPackedCards(cards, available, gap, [](auto, auto, auto) {});
    }
    inline std::vector<WholeCardPage> PackMeasuredCardLines(const MeasuredCards& cards,
        float available, float gap) {
        std::vector<WholeCardPage> lines;
        WalkPackedCards(cards, available, gap, [&](auto id, bool start, float width) {
            if (start) lines.emplace_back();
            lines.back().ids.push_back(id);
            lines.back().width = width;
        });
        return lines;
    }
    template<class Measure>
    std::vector<WholeCardPage> PackCardLines(const RowIds& ids, float available,
        float gap, Measure measure) {
        return PackMeasuredCardLines(MeasureCards(ids, measure), available, gap);
    }

    inline constexpr std::size_t MaxGridLines = 3;
    struct ColumnPlan {
        std::vector<WholeCardPage> columns;
        float contentHeight{}, cardWidth{};
        bool scroll{};
    };
    inline ColumnPlan PlanMeasuredColumns(const MeasuredCards& cards, float width,
        float height, std::size_t limit, float gap) {
        height = std::max(1.0F, height);
        limit = std::clamp(limit, std::size_t{1}, MaxGridLines);
        float total = 0, maxCard = 0;
        for (const auto& card : cards) {
            total += card.length + gap;
            maxCard = std::max(maxCard, card.length);
        }
        float fitHeight = std::max(height, maxCard);
        if (CountCardLines(cards, fitHeight, gap) > limit) {
            // Search using counts only. No allocations or repeated text
            // measurement inside the 18-step overflow search.
            float lo = fitHeight, hi = std::max(lo, total);
            for (unsigned i = 0; i < 18; ++i) {
                const auto mid = (lo + hi) * .5F;
                if (CountCardLines(cards, mid, gap) > limit) lo = mid;
                else hi = mid;
            }
            fitHeight = hi + .01F;
        }
        auto cols = PackMeasuredCardLines(cards, fitHeight, gap);
        float h = 0;
        for (const auto& col : cols) h = std::max(h, col.width);
        return {std::move(cols), h, width, h > height + .01F};
    }
    inline std::size_t CountVisibleOptions(const EcoMenuCategory& category) {
        return std::count_if(category.options.begin(),category.options.end(),[](const auto& o){return Visible(o);});
    }
    inline std::size_t CountVisibleCategories(const EcoWeaponMenu& menu) {
        return std::count_if(menu.categories.begin(),menu.categories.end(),[](const auto& c){return Visible(c);});
    }
    template<class Item,class Index,class Measure>
    MeasuredCards MeasureVisibleCards(const std::vector<Item>& items,Index index,Measure measure) {
        // RuntimeState assigns unique IDs when constructing each menu.
        // Preserve the authoritative order and avoid a repeated ID search.
        MeasuredCards cards;
        cards.reserve(items.size());
        for(const auto& item:items) if(Visible(item)) cards.push_back({index(item),measure(item)});
        return cards;
    }
    inline RowIds VisibleCategoryIds(const EcoWeaponMenu& menu) {
        RowIds ids;
        ids.reserve(menu.categories.size());
        for (const auto& category : menu.categories)
            if (Visible(category)) ids.push_back(category.categoryIndex);
        return ids;
    }
    inline RowIds VisibleOptionIds(const EcoMenuCategory& category) {
        RowIds ids;
        ids.reserve(category.options.size());
        for (const auto& option : category.options)
            if (Visible(option)) ids.push_back(option.optionIndex);
        return ids;
    }
    struct HorizontalCursor {
        std::optional<std::uint32_t> category, option;
        void Sync(const EcoMenuCategory& current) {
            if (category != current.categoryIndex) {
                category = current.categoryIndex;
                option.reset();
            }
            std::optional<std::uint32_t> first,installed;
            for(const auto& entry:current.options) {
                if(!Visible(entry)) continue;
                if(option==entry.optionIndex) return;
                if(!first) first=entry.optionIndex;
                if(!installed&&Installed(entry)) installed=entry.optionIndex;
            }
            option=installed?installed:first;
        }
    };
}
