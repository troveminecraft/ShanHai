#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace terrain_runtime::locate_suggestions {
inline constexpr std::string_view enumPrefix = "PeakarmaLocateBiome_";
inline constexpr std::string_view catalogMarker = "peakarma:super_glacier";

inline constexpr std::string_view whitespace = " \t\r\n";

inline void skipSpace(std::string_view &text) {
    text.remove_prefix(std::min(text.find_first_not_of(whitespace), text.size()));
}

inline bool takeWord(std::string_view &text, std::string_view word) {
    auto end = text.find_first_of(whitespace);
    if (end == text.npos || end != word.size())
        return false;
    for (std::size_t i = 0; i < end; ++i) {
        char c = text[i];
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if (c != word[i])
            return false;
    }
    text.remove_prefix(end);
    skipSpace(text);
    return true;
}

inline bool takeLocateBiome(std::string_view &line) {
    skipSpace(line);
    if (line.starts_with('/'))
        line.remove_prefix(1);
    return takeWord(line, "locate") && takeWord(line, "biome");
}

inline bool editingBiome(std::string_view line, std::size_t cursor) {
    auto prefix = line.substr(0, cursor);
    return takeLocateBiome(prefix) && prefix.find_first_of(whitespace) == prefix.npos;
}

inline std::string_view optionId(std::string_view text) {
    skipSpace(text);
    auto line = text;
    if (takeLocateBiome(line))
        text = line; // Some callers supply a complete insertion.
    if (text.starts_with('"'))
        text.remove_prefix(1);
    return text.substr(0, text.find_first_of(" \t\r\n\""));
}

template <class Options> void hideVanilla(Options &options) {
    std::erase_if(options, [](auto const &option) {
        return optionId(*option.tabCompleteText).starts_with("minecraft:") ||
               optionId(*option.visualText).starts_with("minecraft:");
    });
}

// Bedrock merges hard enums by name when it builds the client's command grammar.
// Move the mod IDs and their constraints into locate's own enum. Other command
// parameters keep their engine enum, strings, and flags.
template <class Packet> void scopeAdvertisedEnum(Packet &packet, unsigned enumBit, unsigned indexMask) {
    auto &enums = *packet.mEnums;
    auto const &strings = *packet.mEnumValues;
    auto modId = [&](unsigned id) { return id < strings.size() && strings[id].starts_with("peakarma:"); };
    for (auto &command : *packet.mCommands) {
        if (*command.name != "locate")
            continue;
        for (auto &overload : *command.overloads) {
            for (auto &param : *overload.params) {
                unsigned symbol = param.parseSymbol;
                if (*param.name != "biome" || !(symbol & enumBit))
                    continue;
                auto index = symbol & indexMask;
                if (index >= enums.size() || enums[index].name->starts_with(enumPrefix))
                    continue;
                std::string scopedName(enumPrefix);
                scopedName += *enums[index].name;
                auto existing = std::find_if(enums.begin(), enums.end(),
                                             [&](auto const &e) { return *e.name == scopedName; });
                if (existing != enums.end()) {
                    param.parseSymbol =
                        (symbol & ~indexMask) | static_cast<unsigned>(existing - enums.begin());
                    continue;
                }
                auto const &ids = *enums[index].values;
                if (std::none_of(ids.begin(), ids.end(), [&](unsigned i) {
                        return i < strings.size() && strings[i] == catalogMarker;
                    }))
                    continue;
                if (enums.size() > indexMask)
                    continue;
                auto scoped = enums[index];
                scoped.name = std::move(scopedName);
                std::erase_if(*scoped.values, [&](unsigned id) { return !modId(id); });
                auto target = static_cast<unsigned>(enums.size());
                enums.push_back(scoped);
                std::erase_if(*enums[index].values, modId);
                for (auto &constraint : *packet.mConstraints) {
                    if (constraint.enumSymbol == index && modId(constraint.enumValueSymbol))
                        constraint.enumSymbol = target;
                }
                param.parseSymbol = (symbol & ~indexMask) | target;
            }
        }
        break;
    }
}
}
