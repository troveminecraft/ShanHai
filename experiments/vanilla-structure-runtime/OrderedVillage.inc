bool arrangeVillage(StructureStart &start, VillagePlan &result, ChunkPos cp, uint seed, int biome,
                    LegacyJigsawPlacement::PieceFactory const &factory) {
    if (!factory)
        throw std::runtime_error("Native village piece factory unavailable");
    worldgen_rules::VillageBlueprint source{{cp.x, cp.z}, seed, biome, {}};
    // Packing only needs immutable template bounds, never a copy of all blocks.
    for (auto const &ptr : *start.pieces) {
        auto const &p = *static_cast<PoolElementStructurePiece *>(ptr.get());
        worldgen_rules::StructureBlueprintPiece b;
        b.box = sharedBox(*p.mBoundingBox);
        b.origin = {p.mPosition->x, p.mPosition->y, p.mPosition->z};
        b.rotation = int(p.mRotation);
        b.location = *p.mElement.mLocation;
        b.rigid = p.mElement.getProjection() == Projection::Rigid;
        b.kind = p.mElement.type() == StructurePoolElementType::Single
                     ? worldgen_rules::StructurePieceKind::Template
                     : worldgen_rules::StructurePieceKind::Other;
        source.pieces.push_back(std::move(b));
    }
    // Lot and road fitting uses height, biome and water. The extra four-neighbour
    // rock-slope evaluation is unused, and used to run under the planning lock.
    auto sample = structureSiteSampler();
    auto plan = planningTerrain.recipe().at("config").value("orderedVillages", 0) >= 2
                    ? worldgen_rules::clusterVillage(source, sample)
                    : worldgen_rules::orderVillage(source, sample);
    J ordered = {{"baselineBuildings", plan.baseline},
                 {"targetBuildings", plan.target},
                 {"accepted", plan.accepted},
                 {"reason", plan.rejection},
                 {"surfaceQueries", plan.surfaceQueries}};
    if (!plan.accepted) {
        result.diagnostics["ordered"] = std::move(ordered);
        return false;
    }
    ordered["actualBuildings"] = plan.target;
    J diagnostics = result.diagnostics;
    diagnostics["ordered"] = std::move(ordered);
    // Keep the original pieces and their population markers together if any
    // native clone, move or bounds pass fails. Only first copies retain residents.
    terrain_runtime::replaceVillageLots(
        *start.pieces, *start.boundingBox, result.populationPieces, plan.lots,
        [&](auto const &lot) {
            auto const &p = *static_cast<PoolElementStructurePiece *>((*start.pieces)[lot.prototype].get());
            auto junction = *p.mJigsawJunction;
            return factory(p.mElement, *p.mPosition, p.mRotation, p.mGenDepth, junction, *p.mBoundingBox,
                           *p.mRefPos);
        },
        [](auto &piece, auto const &lot) { piece.moveBoundingBox(lot.delta.x, lot.delta.y, lot.delta.z); },
        [&] { bedrock_compat::calculateBoundingBox(start); });
    result.plannedRoads.swap(plan.roads);
    result.diagnostics.swap(diagnostics);
    return true;
}
