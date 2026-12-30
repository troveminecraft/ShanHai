void smallUndergroundPockets(int x0, int z0, std::vector<uint16_t> &raw,
                             std::array<Surface, 256> const &surfaces) {
    features::smallUndergroundPockets(x0, z0, Height, terrainSeed, field.highMountainUndergroundEnabled(),
                                      raw, surfaces);
}
