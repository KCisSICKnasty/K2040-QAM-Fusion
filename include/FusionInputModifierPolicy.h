#pragma once

namespace k2040::input_modifiers {
constexpr unsigned ModifierBit(unsigned vk) {
    switch (vk) {
    case 0x10: // VK_SHIFT
    case 0xA0: // VK_LSHIFT
    case 0xA1: // VK_RSHIFT
        return 1;
    case 0x11: // VK_CONTROL
    case 0xA2: // VK_LCONTROL
    case 0xA3: // VK_RCONTROL
        return 2;
    case 0x12: // VK_MENU
    case 0xA4: // VK_LMENU
    case 0xA5: // VK_RMENU
        return 4;
    default:
        return 0;
    }
}

constexpr bool Relevant(unsigned vk, unsigned configuredModifiers) {
    return (ModifierBit(vk) & configuredModifiers) != 0;
}

class ModifierState {
public:
    constexpr void Update(unsigned vk, bool down) {
        switch (vk) {
        case 0x10: shift_[0] = down; break;
        case 0xA0: shift_[1] = down; break;
        case 0xA1: shift_[2] = down; break;
        case 0x11: control_[0] = down; break;
        case 0xA2: control_[1] = down; break;
        case 0xA3: control_[2] = down; break;
        case 0x12: alt_[0] = down; break;
        case 0xA4: alt_[1] = down; break;
        case 0xA5: alt_[2] = down; break;
        default: break;
        }
    }

    constexpr unsigned Current() const {
        const auto any = [](const bool (&keys)[3]) {
            return keys[0] || keys[1] || keys[2];
        };
        return (any(shift_) ? 1u : 0u) |
            (any(control_) ? 2u : 0u) |
            (any(alt_) ? 4u : 0u);
    }

    constexpr void Replace(unsigned modifiers) {
        Reset();
        shift_[0] = (modifiers & 1u) != 0;
        control_[0] = (modifiers & 2u) != 0;
        alt_[0] = (modifiers & 4u) != 0;
    }

    constexpr void Reset() {
        for (auto& key : shift_) key = false;
        for (auto& key : control_) key = false;
        for (auto& key : alt_) key = false;
    }

private:
    bool shift_[3]{};
    bool control_[3]{};
    bool alt_[3]{};
};
}
