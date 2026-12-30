double glacierFringeSnow(double distance, double collar, double x, double z) const {
    if (distance >= collar)
        return 0;
    if (distance <= 0)
        return 1;
    double shape = clamp(.5 + glacierNoise.at(x / 290. + 11., z / 290. - 19.), 0., 1.);
    return 1 - smooth(0., collar * (.80 + .20 * shape), distance);
}
double cherrySnowAtCenter(Surface const &center, int wx, int wz) {
    double climate = surfaceTemperature(center, wx, wz);
    double cover = std::max(1 - smooth(.20, .34, climate),
                            smooth(335 + 65 * climate, 410 + 65 * climate, center.height));
    double x = wx - 32768, z = wz - 32768, collar = profile.surface.glacierHaloBlocks;
    for (auto const &r : iceAtlas) {
        double dx = x - r.x, dz = z - r.z, elliptic = std::hypot(dx / r.rx, dz / r.rz);
        double distance = elliptic > 0 ? std::hypot(dx, dz) * (1. - 1.08 / elliptic) : -r.rx;
        cover = std::max(cover, glacierFringeSnow(distance, collar, x, z));
    }
    return cover;
}
void applySnowVariant(Surface &s, int wx, int wz) {
    if (!elevationVariants)
        return;
    s.parentBiome = s.biome;
    s.altitudeBand = elevation::band(s.height);
    if (s.volcanic * s.volcanicDeposit > .12 && s.height >= seaLevelValue - 3 &&
        s.height <= seaLevelValue + 1 && !s.closedBasin && !s.lake) {
        s.lavaSeaContact = s.water == seaLevelValue && s.height < seaLevelValue;
        if (!s.lavaSeaContact)
            for (auto [dx, dz] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
                auto n = base(wx + dx, wz + dz);
                if (n.water == seaLevelValue && n.height < seaLevelValue && !n.closedBasin && !n.lake)
                    s.lavaSeaContact = true;
            }
    }
    double x = wx - 32768, z = wz - 32768;
    double climate =
        regionalClimateTransitions && s.ecologyT >= 0 ? s.ecologyT : surfaceTemperature(s, wx, wz);
    double regionalCold = 1 - smooth(.20, .34, climate);
    double altitudeCold = smooth(335 + 65 * climate, 410 + 65 * climate, s.height);
    double halo = 0, vegetation = 1;
    // Distance is measured outside the glacier ellipse. The saved recipe keeps
    // the former 1,024-block collar; new worlds retreat completely within 512.
    double collar = profile.surface.glacierHaloBlocks;
    for (auto const &r : iceAtlas) {
        double distance;
        if (regionalClimateTransitions) {
            double dx = x - r.x, dz = z - r.z;
            if (std::abs(dx) > r.rx * 1.08 + collar || std::abs(dz) > r.rz * 1.08 + collar)
                continue;
            double elliptic = std::hypot(dx / r.rx, dz / r.rz);
            distance = elliptic > 0 ? std::hypot(dx, dz) * (1. - 1.08 / elliptic) : -r.rx;
            halo = std::max(halo, glacierFringeSnow(distance, collar, x, z));
        } else {
            double angle = std::atan2(z - r.z, x - r.x);
            double radius = 1 / std::hypot(std::cos(angle) / r.rx, std::sin(angle) / r.rz);
            distance = std::hypot(x - r.x, z - r.z) - radius * 1.08;
            halo = std::max(halo, 1 - smooth(collar * .5, collar, distance));
        }
        vegetation = std::min(vegetation, smooth(-256, collar, distance));
    }
    // Vegetation thins continuously through the collar into the glacier body.
    if (profile.surface.glacierEcology)
        s.glacierVegetation = vegetation;
    s.glacierSnow = halo;
    s.snowCover = std::max({regionalCold, altitudeCold, halo});
    // Exposed hot ground cannot retain snow; cold volcanic outskirts can.
    s.snowCover *= 1 - smooth(.05, .35, s.volcanoHeat);
    if (s.lava >= s.height)
        s.snowCover = 0;
    if (regionalClimateTransitions) {
        if (extendedClimateBiomes && s.biome == forest_capabilities::Cherry) {
            auto grove = cherryGroveAt(wx, wz);
            if (grove.valid && grove.coreSnow > .35) {
                double blend = 1 - smooth(64., 90., std::hypot(wx - grove.x, wz - grove.z));
                s.snowCover = std::max(s.snowCover, grove.coreSnow * blend);
            }
        }
        // One broad boundary drives the generated cover and the native temperature.
        // A narrow band of local detail keeps the margin uneven without scattering
        // separate snow islands across the full width of the foothills.
        if (s.snowCover > 0) {
            double broad = glacierNoise.at((x + .34 * z) / 173. + 37., (z - .34 * x) / 173. - 53.);
            double detail = glacierNoise.at(x / 69. - 7., z / 69. + 19.);
            s.climateSnowThreshold = float(.49 + .18 * broad + .045 * detail);
        }
        if (s.biome < 29 && s.climateSnowThreshold >= 0 && s.snowCover >= s.climateSnowThreshold)
            s.climateBiome = s.biome + 29;
        // In a glacial river the wet channel and its native biome must use the
        // same freeze boundary. A snowy bank can border an open river. Receiving
        // lake cells keep the lake's own climate and surface rules.
        if (!s.lake && s.water > s.height && (s.river > 0 || s.riverDeposit) &&
            (s.biome == 18 || s.biome == 19) && (halo > 0 || s.glacier > .35)) {
            if (!glacialWaterClimate(s))
                s.climateBiome = 18;
            else if (s.biome == 18)
                s.climateBiome = 47;
        }
        bool inlandPool = s.kind == 1 && s.surf == 5 && !s.river && s.lava < s.height;
        if ((s.lake == 1 || inlandPool) && s.water > s.height && s.water <= seaLevelValue + 64 &&
            halo < .08 && s.glacier < .08) {
            s.openLowlandLake = true;
            s.lakeFrozen = false;
            if (s.biome == 19)
                s.biome = s.parentBiome = 18;
            if (s.biome == 18 || inlandPool)
                s.climateBiome = 18; // Keep the native water climate through the snow pass.
        }
        bool frozenForest = s.climateSnowThreshold >= 0 && s.snowCover >= s.climateSnowThreshold &&
                            s.water < s.height && s.lava < s.height;
        if (extendedClimateBiomes && s.biome == forest_capabilities::Cherry && frozenForest) {
            s.climateBiome = forest_capabilities::SnowyCherry;
        } else if (extendedClimateBiomes && s.height >= 300 && s.superGlacier > .5 && s.glacier > .5 &&
                   s.water < s.height && s.lava < s.height && !s.kind && !s.river && !s.lake) {
            s.climateBiome = forest_capabilities::GlacialHighPeaks;
        } else if (frozenForest &&
                   (s.biome == forest_capabilities::Dark || s.biome == forest_capabilities::Pale ||
                    s.biome == forest_capabilities::Dappled)) {
            s.climateBiome =
                29 + 9; // Existing cold forest palette; ecological tree identity is kept on Surface.
        }
    }
    auto weights = elevation::bands(s.height);
    s.treeD *= 1 - .22 * weights[1] - .55 * weights[2];
    s.treeD *= 1 - .75 * smooth(.6, 1., s.snowCover);
    if (s.riftWeight > .1)
        s.rockCap = std::max(s.rockCap, s.riftWeight);
    // Snow is a skin, so the parent biome, sand, terracotta, mycelium and
    // underwater materials remain identifiable beneath it.
}
