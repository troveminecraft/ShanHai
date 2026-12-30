#pragma once
#include "StructureTemplateSources.h"
#include "StructureTemplateWarmup.h"

namespace terrain_runtime::structure_templates {

// The native manager belongs to the current level. Each binding supplies
// a lookup returning only the dimensions, and lives for its original batch.
template <class VanillaFolder, class BindLookup, class OnLoaded>
void loadGroup(TemplateGroup group, VanillaFolder &&vanillaFolder, BindLookup &&bindLookup,
               OnLoaded &&onLoaded) {
    auto load = [&](auto &&lookup, std::string const &name, char const *missing) {
        auto size = lookup(name);
        if (size.x <= 0 || size.y <= 0 || size.z <= 0)
            throw std::runtime_error(std::string(missing) + name);
        onLoaded(name);
    };

    switch (group) {
    case TemplateGroup::Village: {
        auto vanilla = vanillaFolder();
        auto lookup = bindLookup();
        visitVillageTemplates(vanilla,
                              [&](auto const &name) { load(lookup, name, "Village template missing: "); });
        break;
    }
    case TemplateGroup::Mansion: {
        auto archive = mansionArchive(vanillaFolder());
        auto lookup = bindLookup();
        archive.visit("mansion",
                      [&](auto const &name) { load(lookup, name, "Mansion native template missing: "); });
        break;
    }
    case TemplateGroup::Fossil:
        visitFossilTemplates(
            [&](auto const &name) { load(bindLookup(), name, "Missing native fossil template: "); });
        break;
    }
}

} // namespace terrain_runtime::structure_templates
