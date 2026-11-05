// Called by the existing level-thread startup/tick hooks. The world's
// StructureManager owns the loaded templates. Keep only their readiness in
// StructureSession, and finish every native load under the original stage lock.
struct NativeTemplateBatch {
    std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
    J names = J::array();
};

void warmNativeTemplates(Level& level, TemplateGroup group) {
    namespace sources = terrain_runtime::structure_templates;
    auto eligible = [&] {
        if ((group == TemplateGroup::Mansion && !mansionHabitatAvailable) ||
            (group == TemplateGroup::Fossil && !smallFeaturesEnabled))
            return false;
        return bedrock_compat::levelName(level.getLevelData()) == activeWorld;
    };
    auto load = [&] {
        NativeTemplateBatch batch;
        auto loadName = [&](auto&& manager, std::string const& name, char const* missing) {
            auto size = manager->getOrCreateLegacy(name).rawSize();
            if (size.x <= 0 || size.y <= 0 || size.z <= 0)
                throw std::runtime_error(std::string(missing) + name);
            batch.names.push_back(name);
        };
        switch (group) {
        case TemplateGroup::Village: {
            auto vanilla = vanillaFolder();
            auto manager = level.getStructureManager();
            sources::visitVillageTemplates(vanilla, [&](auto const& name) {
                loadName(manager, name, "Village template missing: ");
            });
            break;
        }
        case TemplateGroup::Mansion: {
            auto archive = sources::mansionArchive(vanillaFolder());
            auto manager = level.getStructureManager();
            archive.visit("mansion", [&](auto const& name) {
                loadName(manager, name, "Mansion native template missing: ");
            });
            break;
        }
        case TemplateGroup::Fossil:
            sources::visitFossilTemplates([&](auto const& name) {
                loadName(level.getStructureManager(), name, "Missing native fossil template: ");
            });
            break;
        }
        return batch;
    };
    auto report = [&](NativeTemplateBatch const& batch) {
        char const* filename = group == TemplateGroup::Village ? "village-template-warmup.json" :
                               group == TemplateGroup::Mansion ? "mansion-template-warmup.json" :
                                                                 "fossil-template-warmup.json";
        std::ofstream out(folder / filename);
        J row{{"count", batch.names.size()}, {"names", batch.names},
              {"ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - batch.began).count()}};
        if (group != TemplateGroup::Fossil)
            row["world"] = activeWorld;
        if (group == TemplateGroup::Mansion)
            row["terrainChunksGenerated"] = 0;
        out << row.dump(2);
    };
    structureSession.templates.warm(group, stageMutex, eligible, load, report);
}
