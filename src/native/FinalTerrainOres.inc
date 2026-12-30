// Cold-path adapter from the existing ice planners to independent value
// descriptors. It does not own the ore cache or perform exposure decisions.
using OreHaloCarves = features::OreHaloCarves;
features::OreExposureCache oreHaloCarves;
void planOreIceCarves(OreHaloCarves &a, Surface const &s, int X, int Z) {
    if (s.superGlacier > .02 && s.glacier > .02 && !s.kind && !s.river && !s.lake && !s.fluvialType &&
        s.wetland <= .01 && s.water < s.height && s.scarp <= .01 && s.cliffLow == -32768) {
        auto r = riftAt(X, Z);
        if (r.cut > 0) {
            double n = fractureNoise.at(X / 110., Z / 110.),
                   m = fractureNoise.at(X / 110. + 37., Z / 110. - 61.);
            double fade = s.superGlacier * (s.glacier >= .65 ? 1.
                                                             : std::max(0., (.65 / .47) * (s.glacier - .18) /
                                                                                std::max(.001, s.glacier)));
            int top = s.height + int(std::floor(fade * snowBodyLift(n, m, r)));
            a.rift = closedRiftGeometry(X, Z, top, r, n, m);
        }
    }
    if (s.glacier > .65 && !s.kind && !s.river && !s.lake && s.water < s.height && s.wetland <= .01) {
        for (int gz = int(std::floor((Z - 24) / 128.)); gz <= int(std::floor((Z + 24) / 128.)); ++gz)
            for (int gx = int(std::floor((X - 24) / 128.)); gx <= int(std::floor((X + 24) / 128.)); ++gx) {
                auto d = detailSite(gx, gz);
                if (d.type == 3 && std::abs(X - d.x) <= 24 && std::abs(Z - d.z) <= 24)
                    a.details.push_back(d);
            }
    }
}
bool finalOreAir(Surface const &s, int wx, int y, int wz) {
    // Original air remains an exclusion even if a later overlay covers it.
    // Material must short-circuit before querying sparse plans or their cache.
    if (field.material(s, wx, y, wz) == 0)
        return true;
    return oreHaloCarves.afterMaterialAir(
        s, wx, y, wz, features::OreExposureView{grottoColumns(), landscapeNoise},
        [&](OreHaloCarves &a, int X, int Z) { planOreIceCarves(a, s, X, Z); });
}
KARMA_NOINLINE void cleanupSnowSupports(std::vector<uint16_t> &raw,
                                        std::array<Surface, 256> const &surfaces) {
    features::cleanupSnowSupports(Height, raw, surfaces);
}
