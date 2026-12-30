#pragma once
// Native plan value types only. Their member order and initializers match the
// historical host definitions; pointers remain borrowed from native owners.
// Keep SDK includes here, outside the generic runtime plan-cache boundary.
#include "BedrockStructure.h"
#include "native/Noise.h"
#include "rules/FrozenCapture.h"
#include "rules/FrozenTemplates.h"
#include "rules/ScatteredExecution.h"
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace lab {
using J = nativegen::J;
using Start = RandomScatteredLargeFeatureDetails::ScatteredFeatureStart;

struct IglooPart {
    LegacyStructureTemplate *model;
    BlockPos pos;
    BoundingBox bounds;
    worldgen_rules::IglooTemplateRole role;
};

struct IglooLayout {
    Rotation rotation = Rotation::None;
    uint seed = 0;
    int ladders = 0;
    BoundingBox bounds;
    std::vector<IglooPart> parts;
    std::shared_ptr<worldgen_rules::FrozenIglooProgram const> program;
};

struct AutoBlueprint {
    Start *start = nullptr;
    int lo = 0, hi = 0;
    std::unique_ptr<IglooLayout> igloo;
    bool templeReady = false;
    std::map<std::array<int, 3>, std::pair<Block const *, Block const *>> templeWrites;
    std::map<std::array<int, 3>, std::pair<std::string, int>> templeLoot;
    std::shared_ptr<worldgen_rules::FrozenCaptureProgram const> temple;
    std::optional<worldgen_rules::ScatteredFragmentRecipe> fragments;
};

struct VillagePad {
    BoundingBox box;
    int height;
};

struct VillageSpawn {
    BlockPos pos;
    std::string definition;
};

struct VillageOasisCell {
    int floor, water;
    bool green;
};

struct VillagePlan {
    std::map<worldgen_rules::VillageXZ, int> plannedRoads;
    std::vector<bool> populationPieces;
    std::shared_ptr<worldgen_rules::VillageLayoutPlan> sharedLayout;
    worldgen_rules::VillageBlueprint sharedBlueprint;
    std::map<std::pair<int, int>, std::pair<int, int>> roadSurfaceFix;
    std::map<std::pair<int, int>, std::vector<std::pair<BlockPos, Block const *>>> paddingGroundWrites;
    std::map<std::pair<int, int>, VillageOasisCell> oasis;
    StructureStart *start = nullptr;
    J diagnostics;
    std::vector<VillagePad> pads;
    std::map<std::pair<int, int>, int> foundations;
    std::map<std::pair<int, int>, int> fittedGround;
    std::map<std::array<int, 3>, Block const *> templateBlocks;
    std::set<StructurePiece const *> blockedFeatures;
    std::vector<std::pair<BlockPos, std::string>> witnesses;
    std::vector<VillageSpawn> spawns;
    std::vector<BlockPos> wallPositions;
    bool decorReady = false;
    std::map<std::array<int, 3>, Block const *> decorWrites;
};

struct ExtraPlan {
    StructureStart *start = nullptr;
    J diagnostics;
    VillagePlan terrain;
    int floor = -32768;
    std::set<std::array<int, 3>> wallPositions;
    bool portalReady = false;
    std::map<std::array<int, 3>, std::pair<Block const *, Block const *>> portalWrites;
    std::map<std::array<int, 3>, std::pair<std::string, int>> portalChests;
    std::shared_ptr<worldgen_rules::FrozenRuinProgram const> ruins;
    std::shared_ptr<worldgen_rules::FrozenCaptureProgram const> portal;
};
} // namespace lab
