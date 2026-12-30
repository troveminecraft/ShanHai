void surfaceFlora(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                  bool footprint = false) {
    features::surfaceFlora(
        x0, z0, Height, terrainSeed, {profile.surface.surfaceMoss, footprint}, raw, surfaces, understoryNoise,
        [&](Surface const &s, int x, int z) { return glacierPlantKept(s, x, z); },
        [&](int x, int z) { return nativeReserved(x, z); });
}
