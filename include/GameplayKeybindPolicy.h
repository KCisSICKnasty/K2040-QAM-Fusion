#pragma once
// Independent Quick Attach gameplay chords; never mutate the shared MCM registry.
#include <array>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace k2040::gameplay_keys {
struct OemKey {
    std::string_view name;
    unsigned virtualKey;
};

inline constexpr std::array<OemKey, 11> OemKeys{{
    {"OEM_1", 0xBA}, {"OEM_PLUS", 0xBB}, {"OEM_COMMA", 0xBC},
    {"OEM_MINUS", 0xBD}, {"OEM_PERIOD", 0xBE}, {"OEM_2", 0xBF},
    {"OEM_3", 0xC0}, {"OEM_4", 0xDB}, {"OEM_5", 0xDC},
    {"OEM_6", 0xDD}, {"OEM_7", 0xDE},
}};

constexpr const OemKey* FindOemKey(std::string_view name) {
    for (const auto& key : OemKeys)
        if (key.name == name) return &key;
    if (name == "OEM1") return &OemKeys[0];
    if (name == "OEM7") return &OemKeys[10];
    return nullptr;
}

constexpr const OemKey* FindOemKey(unsigned virtualKey) {
    for (const auto& key : OemKeys)
        if (key.virtualKey == virtualKey) return &key;
    return nullptr;
}

// The unmodified F3 key is reserved for the shared settings opener.
constexpr bool IsReservedChord(unsigned code,unsigned modifiers) {
    return code==114&&!modifiers;
}
// A zero key is valid only for the explicit Unbound setting.
inline std::optional<std::pair<unsigned,unsigned>> ParseChord(std::string_view text) {
    if(text=="Unbound") return std::pair{0u,0u};
    if(text.empty()||text.size()>32) return std::nullopt;
    unsigned modifiers=0,code=0;
    while(!text.empty()) {
        const auto end=text.find('+');
        const auto part=text.substr(0,end);
        const unsigned bit=part=="Shift"?1u:part=="Ctrl"?2u:part=="Alt"?4u:0u;
        if(bit) {
            if(modifiers&bit || end==std::string_view::npos) return std::nullopt;
            modifiers|=bit;
            text.remove_prefix(end+1);
            continue;
        }
        if(end!=std::string_view::npos) return std::nullopt;
        if(part.size()==1&&((part[0]>='A'&&part[0]<='Z')||
                            (part[0]>='0'&&part[0]<='9')))
            code=static_cast<unsigned>(part[0]);
        else if(const auto* oem=FindOemKey(part))code=oem->virtualKey;
        else if(part=="Mouse3") code=258;
        else if(part=="Mouse4") code=259;
        else if(part=="Mouse5") code=260;
        else if(part.size()>1&&part.front()=='F') {
            unsigned number=0;
            const auto digits=part.substr(1);
            const auto result=std::from_chars(digits.data(),digits.data()+digits.size(),number);
            if(result.ec!=std::errc{}||result.ptr!=digits.data()+digits.size()||
               number<1||number>12) return std::nullopt;
            code=111+number;
        }
        // Reserve the actual F3 key, including alternative numeric spellings.
        if(!code||IsReservedChord(code,modifiers)) return std::nullopt;
        return std::pair{code,modifiers};
    }
    return std::nullopt;
}
inline bool Valid(std::string_view chord) {
    return ParseChord(chord).has_value();
}
inline std::pair<unsigned,unsigned> ToKeycode(std::string_view chord) {
    return ParseChord(chord).value_or(std::pair{0u,0u});
}
inline std::string FromKeycode(unsigned keycode,unsigned modifiers) {
    if((modifiers&~7u)||IsReservedChord(keycode,modifiers))return {};
    std::string key;
    if((keycode>=65&&keycode<=90)||(keycode>=48&&keycode<=57))key.push_back(char(keycode));
    else if(keycode>=112&&keycode<=123)key="F"+std::to_string(keycode-111);
    else if(const auto* oem=FindOemKey(keycode))key=oem->name;
    else if(keycode==258)key="Mouse3";
    else if(keycode==259)key="Mouse4";
    else if(keycode==260)key="Mouse5";
    else return {};
    const std::string chord=(modifiers&2u?"Ctrl+":"")+
        std::string(modifiers&1u?"Shift+":"")+
        std::string(modifiers&4u?"Alt+":"")+key;
    return chord;
}
}
