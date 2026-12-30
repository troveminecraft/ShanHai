#undef NDEBUG
#include "BiomeCatalog.h"
#include <cassert>
#include <set>
#include <iostream>
int main() {
    using namespace terrain_runtime::biome_catalog;
    assert(chinese("zh_CN") && chinese("zh_TW") && chinese("zh-Hans") && chinese("ZH-hant"));
    assert(!chinese("en_US") && !chinese("ja_JP") && !chinese("") && !chinese("zhuang"));
    std::set<std::string> ids;
    for (auto const &e : entries()) {
        assert(ids.insert(e.id()).second && e.id().starts_with("peakarma:"));
        assert(!e.title(false).empty() && !e.title(true).empty());
        assert(!e.description(false).empty() && !e.description(true).empty());
    }
    assert(find("minecraft:plains") == -1 && find("peakarma:plains") >= 0);
    auto get = [](char const *id) -> Entry const & {
        int i = find(id);
        assert(i >= 0);
        return entries()[i];
    };
    assert(available(get("peakarma:roofed_forest"), 62, true));
    assert(!available(get("peakarma:dappled_forest"), 62, true));
    assert(available(get("peakarma:dappled_forest"), 63, true));
    assert(!available(get("peakarma:mangrove_swamp"), 58, true));
    assert(!available(get("peakarma:snowy_forest"), 29, false));
    assert(!available(get("peakarma:arid_basin"), 63, true));
    nativegen::Surface s;
    s.biome = 9;
    s.snowCover = .9;
    assert(matches(get("peakarma:snowy_forest"), s, true));
    assert(!matches(get("peakarma:forest"), s, true));
    assert(matches(get("peakarma:forest"), s, false));
    assert(!matches(get("peakarma:snowy_desert"), s, true));
    s.biome = 11;
    assert(matches(get("peakarma:snowy_desert"), s, true));
    s.superGlacier = .8;
    s.glacier = .8;
    assert(matches(get("peakarma:super_glacier"), s, true));
    assert(!matches(get("peakarma:glacier"), s, true));
    s.superGlacier = 0;
    assert(matches(get("peakarma:glacier"), s, true));
    s.glacier = s.superGlacier = .35;
    assert(matches(get("peakarma:glacier"), s, true));
    assert(!matches(get("peakarma:super_glacier"), s, true));
    s.closedBasin = true;
    s.basinWeight = .9;
    s.height = 80;
    assert(matches(get("peakarma:inland_basin"), s, true));
    s.height = 150;
    assert(matches(get("peakarma:inland_basin"), s, true));
    s.basinWeight = 0;
    assert(!matches(get("peakarma:inland_basin"), s, true));
    s.volcanic = .7;
    assert(matches(get("peakarma:volcano"), s, true));
    s = {};
    s.biome = forest_capabilities::Cherry;
    s.climateBiome = forest_capabilities::SnowyCherry;
    s.snowCover = .65;
    auto const &snowyCherry = get("peakarma:snowy_cherry_grove");
    assert(!available(snowyCherry, 63, true) && available(snowyCherry, 65, true));
    assert(matches(snowyCherry, s, true) && !matches(get("peakarma:cherry_grove"), s, true));
    assert(nativegen::encodedClimateBiome(s, true) == 63);
    s.biome = 24;
    s.height = 450;
    s.superGlacier = s.glacier = .85;
    s.climateBiome = forest_capabilities::GlacialHighPeaks;
    assert(matches(get("peakarma:glacial_high_peaks"), s, true) &&
           matches(get("peakarma:super_glacier"), s, true));
    assert(nativegen::encodedClimateBiome(s, true) == 64);
    std::cout
        << ids.size()
        << " unique namespaced biomes/landforms; locale, host capabilities, snow and landform matching passed\n";
}
