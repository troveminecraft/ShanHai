bool vanillaOres = false;
bool vanillaOreCondition(int condition, Surface const &s, int i) const {
    return features::vanillaOreCondition(condition, s, caveBiomesEnabled,
                                         field.highMountainUndergroundEnabled(), oreHabitat[i],
                                         oreRockField[i]);
}
KARMA_NOINLINE void vanillaOreProfiles(int x0, int z0, std::vector<uint16_t> &raw,
                                       std::array<Surface, 256> const &surfaces) {
    features::vanillaOreProfiles(
        x0, z0, {Height, terrainSeed, caveBiomesEnabled, field.highMountainUndergroundEnabled()}, raw,
        surfaces, oreRockField, oreHabitat, [&](int x, int z) { return field.surface(x, z, false); },
        [&](Surface const &s, int x, int y, int z) { return finalOreAir(s, x, y, z); });
}
