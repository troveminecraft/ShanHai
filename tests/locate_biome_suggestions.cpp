#undef NDEBUG
#include "BiomeCatalog.h"
#include "LocateBiomeSuggestions.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <optional>
#include <vector>

namespace suggestions = terrain_runtime::locate_suggestions;
namespace catalog = terrain_runtime::biome_catalog;
using Strings = std::vector<std::string>;
using Indices = std::vector<unsigned>;
template <class T> using Field = std::optional<T>; // Mirrors SDK field access without starting Minecraft.
struct Enum {
    Field<std::string> name;
    Field<Indices> values;
};
struct Param {
    Field<std::string> name;
    unsigned parseSymbol;
};
struct Overload {
    Field<std::vector<Param>> params;
};
struct Command {
    Field<std::string> name;
    Field<std::vector<Overload>> overloads;
};
struct Constraint {
    unsigned enumValueSymbol, enumSymbol;
};
struct Packet {
    Field<Strings> mEnumValues;
    Field<std::vector<Enum>> mEnums;
    Field<std::vector<Command>> mCommands;
    Field<std::vector<Constraint>> mConstraints;
};
struct Option {
    Field<std::string> visualText, tabCompleteText;
    unsigned replacementOffset;
    bool operator==(Option const &) const = default;
};
constexpr unsigned enumBit = 0x200000, typeBit = 0x100000, mask = typeBit - 1, flags = enumBit | typeBit;

void checkGrammar(Strings const &advertised) {
    Strings names{"minecraft:plains", "minecraft:forest", "minecraft:village", "biome"};
    Indices biome{0, 1}, ids;
    for (auto const &entry : advertised) {
        auto id = static_cast<unsigned>(names.size());
        ids.push_back(id);
        biome.push_back(id);
        names.push_back(entry);
    }
    std::vector<Enum> enums{{"Biome", biome}, {"Structure", Indices{2}}, {"LocateSubcommand", Indices{3}}};
    std::vector<Param> biomeParams{{"subcommand", flags | 2}, {"biome", flags}};
    std::vector<Overload> overloads{
        {biomeParams}, {std::vector<Param>{{"structure", flags | 1}}}, {biomeParams}};
    std::vector<Command> commands{{"other", std::vector<Overload>{{biomeParams}}}, {"locate", overloads}};
    std::vector<Constraint> constraints{{0, 0}};
    if (!ids.empty())
        constraints.push_back({ids.front(), 0});
    Packet packet{names, enums, commands, constraints};
    auto params = [&](int command, int overload) -> std::vector<Param> const & {
        return *packet.mCommands->at(command).overloads->at(overload).params;
    };
    // Re-serializing a catalogue or seeing multiple overloads must not duplicate it.
    for (int pass = 0; pass < 2; ++pass) {
        suggestions::scopeAdvertisedEnum(packet, enumBit, mask);
        assert(*packet.mEnumValues == names);
        assert(*packet.mEnums->at(0).values == Indices({0, 1}));
        assert(*packet.mEnums->at(1).values == Indices({2}));
        assert(params(0, 0)[1].parseSymbol == flags);
        assert(params(1, 0)[0].parseSymbol == (flags | 2));
        assert(params(1, 1)[0].parseSymbol == (flags | 1));
        assert(packet.mConstraints->front().enumSymbol == 0);
        if (advertised.empty()) {
            assert(packet.mEnums->size() == 3 && params(1, 0)[1].parseSymbol == flags);
        } else {
            assert(packet.mEnums->size() == 4 && *packet.mEnums->back().name == "PeakarmaLocateBiome_Biome");
            assert(*packet.mEnums->back().values == ids);
            assert(params(1, 0)[1].parseSymbol == (flags | 3) && params(1, 2)[1].parseSymbol == (flags | 3));
            assert(packet.mConstraints->back().enumSymbol == 3);
        }
    }
    std::cout << (advertised.empty() ? "ordinary" : "mountains&seas")
              << " locate enum: " << (advertised.empty() ? 2 : advertised.size()) << " entries, "
              << (advertised.empty() ? 2 : 0) << " minecraft: entries\n";
}

void checkChat() {
    using namespace std::string_view_literals;
    for (auto line : {"/locate biome "sv, "locate biome peak"sv, " /LoCaTe\tBIOME   minecraft:"sv})
        assert(suggestions::editingBiome(line, line.size()));
    for (auto line : {"/locate"sv, "/locate biome"sv, "/locate biomes "sv, "/locate structure "sv,
                      "/say locate biome "sv, "/give @s "sv, "/locate biome peakarma:plains "sv})
        assert(!suggestions::editingBiome(line, line.size()));
    auto editing = "/locate biome peakarma:plains elsewhere"sv;
    assert(suggestions::editingBiome(editing, 18) && !suggestions::editingBiome(editing, 8));
    assert(suggestions::optionId("/locate biome \"peakarma:plains\" ") == "peakarma:plains");
    std::vector<Option> mixed{{"minecraft:plains", "plains", 3},
                              {"peakarma:plains", "peakarma:plains", 14},
                              {"Desert", "/locate biome minecraft:desert", 18},
                              {"\"minecraft:forest\"", "forest", 21},
                              {"other:forest", "other:forest", 26}};
    auto expected = std::vector<Option>{mixed[1], mixed[4]};
    suggestions::hideVanilla(mixed);
    assert(mixed == expected); // Preserve Bedrock's Tab text, offsets and order.
    std::vector<Option> nativePrefix{{"minecraft:ocean", "minecraft:ocean", 14}};
    suggestions::hideVanilla(nativePrefix);
    assert(nativePrefix.empty());
}

int main(int argc, char **argv) {
    checkGrammar({});
    checkChat();
    for (auto palette : {63u, 65u}) {
        Strings names;
        for (auto const &e : catalog::entries())
            if (catalog::available(e, palette, true))
                names.push_back(e.id());
        checkGrammar(names);
    }
    if (argc == 2) {
        std::ifstream input(argv[1]);
        assert(input.is_open());
        Strings saved;
        for (std::string id; std::getline(input, id);) {
            assert(catalog::find(id) >= 0);
            saved.push_back(id);
        }
        assert(!saved.empty());
        checkGrammar(saved);
    }
    checkGrammar({}); // A later ordinary world still advertises its native list.
}
