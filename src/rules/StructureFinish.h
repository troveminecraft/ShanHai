#pragma once
#include "StructurePlan.h"
namespace worldgen_rules {
inline bool structureGroundPlant(std::string_view name) {
    return name == "minecraft:poppy" || name == "minecraft:dandelion" || name == "minecraft:blue_orchid" ||
           name == "minecraft:allium" || name == "minecraft:azure_bluet" || name.ends_with("_tulip") ||
           name == "minecraft:oxeye_daisy" || name == "minecraft:cornflower" ||
           name == "minecraft:lily_of_the_valley" || name == "minecraft:sunflower" ||
           name == "minecraft:lilac" || name == "minecraft:rose_bush" || name == "minecraft:peony" ||
           name == "minecraft:snow_layer" || name == "minecraft:short_grass" ||
           name == "minecraft:tall_grass" || name == "minecraft:fern" || name == "minecraft:large_fern" ||
           name == "minecraft:deadbush";
}
inline std::optional<std::array<int, 4>> structurePlantReservation(StructureBox const &b, int margin = 12) {
    if (b.max.x < b.min.x || b.max.z < b.min.z)
        return {};
    return std::array<int, 4>{b.min.x + 32768 - margin, b.min.z + 32768 - margin, b.max.x + 32768 + margin,
                              b.max.z + 32768 + margin};
}
// Ruined portals reserve a wide native execution envelope for netherrack
// scatter. That envelope is not the portal's occupied frame footprint.
inline StructureBox portalPlantFootprint(StructureBox const &envelope, StructureBox const &frame) {
    if (!frame.valid() || !envelope.valid() || frame.min.x < envelope.min.x || frame.max.x > envelope.max.x ||
        frame.min.z < envelope.min.z || frame.max.z > envelope.max.z)
        return envelope;
    return frame;
}
// Preserve upstream X/Z/Y order: upper plants observe lower-block removals.
inline bool unsafeStructureSnowSupport(std::string_view support) {
    return support == "minecraft:air" || support == "minecraft:water" ||
           support == "minecraft:flowing_water" || support == "minecraft:lava" ||
           support == "minecraft:flowing_lava" || support == "minecraft:magma";
}
inline bool coveredStructurePlant(std::string_view name) {
    return name == "minecraft:short_grass" || name == "minecraft:tall_grass" || name == "minecraft:fern" ||
           name == "minecraft:large_fern";
}
template <class Name, class Survives, class Clear>
unsigned clearUnsupportedStructurePlants(ChunkPosition cp, int lo, int hi, Name name, Survives survives,
                                         Clear clear, int maxY = 319, bool landscape = false) {
    unsigned count = 0;
    for (int z = cp.z * 16; z < cp.z * 16 + 16; ++z)
        for (int x = cp.x * 16; x < cp.x * 16 + 16; ++x)
            for (int y = std::max(-63, lo); y <= std::min(landscape ? maxY : maxY - 1, hi); ++y) {
                StructurePoint p{x, y, z};
                auto &&plant = name(p);
                if (!structureGroundPlant(plant))
                    continue;
                auto &&support = name(StructurePoint{x, y - 1, z});
                bool exposed =
                    landscape && plant == "minecraft:snow_layer" && unsafeStructureSnowSupport(support);
                if (!exposed && support != "minecraft:grass_path" && survives(p))
                    continue;
                clear(p);
                ++count;
            }
    return count;
}
}
