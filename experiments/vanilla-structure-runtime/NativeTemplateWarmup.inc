// Called by the existing level-thread startup/tick hooks. The world's
// StructureManager owns the loaded templates. Keep only their readiness in
// StructureSession, and finish every native load under the original stage lock.
struct NativeTemplateBatch {
    std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
    J names = J::array();
};

void warmNativeTemplates(Level &level, TemplateGroup group) {
    auto eligible = [&] {
        if ((group == TemplateGroup::Mansion && !mansionHabitatAvailable) ||
            (group == TemplateGroup::Fossil && !smallFeaturesEnabled))
            return false;
        return bedrock_compat::levelName(level.getLevelData()) == activeWorld;
    };
    auto load = [&] {
        NativeTemplateBatch batch;
        auto bindLookup = [&level] {
            return [manager = level.getStructureManager()](std::string const &name) mutable {
                return manager->getOrCreateLegacy(name).rawSize();
            };
        };
        terrain_runtime::structure_templates::loadGroup(
            group, vanillaFolder, bindLookup, [&](std::string const &name) { batch.names.push_back(name); });
        return batch;
    };
    auto report = [&](NativeTemplateBatch const &batch) {
#ifdef SHANHAI_DEV_TOOLS
        char const *filename = group == TemplateGroup::Village   ? "village-template-warmup.json"
                               : group == TemplateGroup::Mansion ? "mansion-template-warmup.json"
                                                                 : "fossil-template-warmup.json";
        std::ofstream out(folder / filename);
        J row{{"count", batch.names.size()},
              {"names", batch.names},
              {"ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - batch.began)
                         .count()}};
        if (group != TemplateGroup::Fossil)
            row["world"] = activeWorld;
        if (group == TemplateGroup::Mansion)
            row["terrainChunksGenerated"] = 0;
        out << row.dump(2);
#endif
    };
    structureSession.templates.warm(group, stageMutex, eligible, load, report);
}
