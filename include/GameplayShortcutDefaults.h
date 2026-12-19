#pragma once
#include <string_view>

namespace k2040::gameplay_keys {
#ifdef K2040_QAM_FUSION
    inline constexpr char kQuickDefault[] = "Mouse4";
    inline constexpr char kBuilderDefault[] = "Unbound";
    inline std::string_view QuickFallback(std::string_view legacy) {
        return legacy == "Shift+K" ? std::string_view{kQuickDefault} : legacy;
    }
    inline std::string_view BuilderFallback(std::string_view legacy) {
        return legacy == "Ctrl+Shift+K" ? std::string_view{kBuilderDefault} : legacy;
    }
#else
    inline constexpr char kQuickDefault[] = "Shift+K";
    inline constexpr char kBuilderDefault[] = "Ctrl+Shift+K";
    inline std::string_view QuickFallback(std::string_view legacy) { return legacy; }
    inline std::string_view BuilderFallback(std::string_view legacy) { return legacy; }
#endif
}
