#include "../src/rules/AddonBuildingCatalog.h"
#include <stdexcept>
using Json = nlohmann::json;
int main() {
    worldgen_rules::AddonBuildingCatalog graph;
    auto add = [&](char const *kind, char const *id, Json fields) {
        fields["description"] = {{"identifier", id}};
        graph.add("features", Json{{kind, fields}});
    };
    graph.add("feature_rules",
              Json{{"minecraft:feature_rules",
                    {{"description", {{"identifier", "one:houses"}, {"places_feature", "one:pick"}}}}}});
    add("minecraft:snap_to_surface_feature", "one:snap", {{"feature_to_snap", "minecraft:room"}});
    add("minecraft:weighted_random_feature", "one:pick",
        {{"features", Json::array({Json::array({"one:snap", 3}), Json::array({"two:loop", 1})})}});
    add("minecraft:sequence_feature", "two:loop", {{"features", {"one:pick"}}});
    add("minecraft:single_block_feature", "two:stone", {{"places_block", "one:pick"}});
    if (!graph.needsBaseFeatures() || !graph.buildingFeatures().empty())
        throw std::logic_error("unresolved graph");
    add("minecraft:structure_template_feature", "minecraft:room", {{"structure_name", "other:room"}});
    // A lower pack cannot turn the already selected non-building feature into a template.
    add("minecraft:structure_template_feature", "two:stone", {{"structure_name", "other:ignored"}});
    graph.add("features", Json{{"minecraft:sequence_feature", {{"description", {{"identifier", false}}}}}});
    if (graph.needsBaseFeatures() ||
        graph.buildingFeatures() !=
            std::set<std::string>{"minecraft:room", "one:pick", "one:snap", "two:loop"})
        throw std::logic_error("incorrect building closure or pack precedence");
    if (graph.rules != std::set<std::string>{"one:houses"})
        throw std::logic_error("custom rule ownership");

    auto addSet = [&](char const *id, Json fields) {
        fields["description"] = {{"identifier", id}};
        graph.add("worldgen/structure_sets", Json{{"minecraft:structure_set", fields}});
    };
    addSet("custom:spread_set", {{"placement", {{"type", "minecraft:random_spread"}}}});
    addSet("custom:spread_short", {{"placement", {{"type", "random_spread"}}}});
    addSet("custom:rings_set", {{"placement", {{"type", "minecraft:concentric_rings"}}}});
    addSet("custom:bad_placement", {{"placement", "invalid"}});
    // Higher-priority pack defines concentric_rings; lower-priority random_spread must not override it.
    addSet("custom:override_set", {{"placement", {{"type", "minecraft:concentric_rings"}}}});
    addSet("custom:override_set", {{"placement", {{"type", "minecraft:random_spread"}}}});
    if (graph.structureSets != std::set<std::string>{"custom:spread_set", "custom:spread_short"})
        throw std::logic_error("unexpected structure_set filtering or precedence");

    auto addJigsaw = [&](char const *id, Json fields) {
        fields["description"] = {{"identifier", id}};
        graph.add("worldgen/structures", Json{{"minecraft:jigsaw", fields}});
    };
    addJigsaw("custom:int_reach", {{"max_distance_from_center", 200}});
    addJigsaw("custom:int_reach", {{"max_distance_from_center", 16}});
    addJigsaw("custom:obj_reach", {{"max_distance_from_center", {{"horizontal", 96}}}});
    addJigsaw("custom:neg_reach", {{"max_distance_from_center", -5}});
    if (graph.reach.at("custom:int_reach") != 128 || graph.reach.at("custom:obj_reach") != 96 ||
        graph.reach.at("custom:neg_reach") != 0)
        throw std::logic_error("unexpected jigsaw reach clamping or precedence");
}
