#pragma once
#include <bit>
#include <cstdint>
#include <optional>
#include <string>
#include <array>
#include "GameplayKeybindPolicy.h"

namespace k2040::fusion_qam {
    // Capture a single button or an ordered two-button chord. Ignore the
    // opening click/confirmation and wait for release before accepting.
    struct PadCapture {
        bool armed = false;
        std::uint32_t first = 0, second = 0, previous = 0;
        bool invalid = false;
        std::optional<std::string> step(std::uint32_t down) {
            if (!armed) {
                if (!down) armed = true;
                return {};
            }
            if (down == previous) return {};
            const auto rising = down & ~previous;
            previous = down;
            if (std::popcount(down) > 2 || std::popcount(rising) > 1) invalid = true;
            if (!invalid && rising) {
                if (!first) first = rising;
                else if (!second && rising != first && (down & first)) second = rising;
                else invalid = true;
            }
            if (down) return {};
            if (invalid) {
                *this = PadCapture{true};
                return {};
            }
            if (!first) return {};
            constexpr std::array names{"A","B","X","Y","LB","RB","LT","RT",
                "Back","Start","LS","RS","DUp","DDown","DLeft","DRight"};
            auto name = [&](std::uint32_t bit) { return names.at(std::countr_zero(bit)); };
            std::string result = name(first);
            if (second) { result += "+"; result += name(second); }
            *this = {};
            return result;
        }
    };
    inline std::optional<std::string> KeyboardChord(unsigned key, unsigned modifiers) {
        auto chord = gameplay_keys::FromKeycode(key, modifiers);
        if (chord.empty()) return {};
        return chord;
    }
}
