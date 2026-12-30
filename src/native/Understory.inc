// Forest-floor placement borrows only this chunk, its exclusions and terrain.
void understory(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                std::vector<Structure> const &structures, std::vector<std::shared_ptr<Giant>> const &trees) {
    features::drawGiantUnderstory(x0, z0, Height, terrainSeed, raw, surfaces, structures, trees,
                                  features::GiantUnderstoryView{field, understoryNoise});
}
