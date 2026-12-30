#pragma once
#include "rules/AddonBuildingCatalog.h"
#include "mc/resources/ResourcePackManager.h"
#include "mc/deps/json/Reader.h"
#include "mc/resources/ResourcePackStack.h"
#include "mc/resources/ResourcePack.h"
#include "mc/resources/PackInstance.h"
#include "mc/deps/core/file/Path.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/world/level/biome/BiomeManager.h"
#include "mc/world/level/biome/components/BiomeDecorationFeature.h"
#include "mc/world/level/biome/systems/BiomeDecorationSystem.h"
#include "mc/world/level/biome/serialization/VanillaBiomeSerialization.h"
#include "mc/world/level/biome/serialization/BiomeDefinitionData.h"
#include "mc/world/level/biome/serialization/BiomeConsolidatedFeatureData.h"
#include "mc/world/level/biome/serialization/BiomeStringList.h"
#include "mc/world/level/levelgen/v2/JigsawStructure.h"
#include "mc/world/level/levelgen/v2/StructureSet.h"
#include "mc/world/level/levelgen/v2/ChunkGeneratorStructureState.h"
#include <entt/container/dense_map.hpp>

// Native serialization fills a default definition whose two optionals start empty.
#ifndef SHANHAI_MC_26_51
inline BiomeDefinitionData::BiomeDefinitionData() = default;
#endif
