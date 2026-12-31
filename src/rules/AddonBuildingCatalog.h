#pragma once
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace worldgen_rules {
// Narrow the decoration replay to rules authored by active packs whose feature
// graph can place a structure. Bedrock still executes the complete chosen graph.
class AddonBuildingCatalog {
    using Json = nlohmann::json;
    std::map<std::string, std::vector<std::string>> children;
    std::set<std::string> templates;
    std::set<std::string> seenFeatures, ruleTargets, seenStructureSets;
    static void references(Json const &value, std::vector<std::string> &out) {
        if (value.is_string())
            out.push_back(value.get<std::string>());
        else if (value.is_array()) {
            for (auto const &item : value)
                references(item, out);
        } else if (value.is_object()) {
            for (auto key : {"places_feature", "feature", "feature_to_snap", "feature_to_place"})
                if (value.contains(key))
                    references(value.at(key), out);
        }
    }

  public:
    std::set<std::string> rules, structureSets;
    std::map<std::string, int> reach;
    std::map<std::string, std::string> targets;
    // First definition wins, following the engine's high-to-low pack stack.
    void add(std::string const &directory, Json const &doc) {
        if (!doc.is_object())
            return;
        for (auto const &[kind, body] : doc.items()) {
            if (!body.is_object() || !body.contains("description"))
                continue;
            auto const &description = body.at("description");
            if (!description.is_object())
                continue;
            auto identifier = description.find("identifier");
            if (identifier == description.end() || !identifier->is_string())
                continue;
            auto const &id = identifier->get_ref<std::string const &>();
            if (id.empty())
                continue;
            if (directory == "feature_rules" && kind == "minecraft:feature_rules" &&
                rules.insert(id).second) {
                auto target = description.find("places_feature");
                if (target != description.end() && target->is_string()) {
                    targets.emplace(id, target->get<std::string>());
                    ruleTargets.insert(target->get<std::string>());
                }
            }
            if (directory == "worldgen/structure_sets" && kind == "minecraft:structure_set" &&
                seenStructureSets.insert(id).second) {
                bool supportedPlacement = true;
                if (auto p = body.find("placement"); p != body.end()) {
                    if (!p->is_object())
                        supportedPlacement = false;
                    else if (auto t = p->find("type"); t != p->end())
                        supportedPlacement =
                            t->is_string() && (t->get_ref<std::string const &>() == "minecraft:random_spread" ||
                                               t->get_ref<std::string const &>() == "random_spread");
                }
                if (supportedPlacement)
                    structureSets.insert(id);
            }
            if (directory == "worldgen/structures" && kind == "minecraft:jigsaw") {
                auto v = body.find("max_distance_from_center");
                int horizontal = 128;
                if (v != body.end() && v->is_number_integer())
                    horizontal = v->get<int>();
                else if (v != body.end() && v->is_object() && v->contains("horizontal") &&
                         v->at("horizontal").is_number_integer())
                    horizontal = v->at("horizontal").get<int>();
                reach.try_emplace(id, std::clamp(horizontal, 0, 128));
            }
            if (directory != "features" || !seenFeatures.insert(id).second)
                continue;
            if (kind == "minecraft:structure_template_feature")
                templates.insert(id);
            for (auto key : {"places_feature", "features", "feature", "feature_to_snap", "feature_to_place",
                             "conditional_features"})
                if (body.contains(key))
                    references(body.at(key), children[id]);
        }
    }
    bool needsBaseFeatures() const {
        auto missing = [&](std::string const &id) {
            return id.starts_with("minecraft:") && !seenFeatures.contains(id);
        };
        if (std::any_of(ruleTargets.begin(), ruleTargets.end(), missing))
            return true;
        for (auto const &[_, edges] : children)
            if (std::any_of(edges.begin(), edges.end(), missing))
                return true;
        return false;
    }
    std::set<std::string> buildingFeatures() const {
        std::map<std::string, std::vector<std::string>> parents;
        for (auto const &[parent, edges] : children)
            for (auto const &child : edges)
                parents[child].push_back(parent);
        auto found = templates;
        std::vector<std::string> pending(found.begin(), found.end());
        while (!pending.empty()) {
            auto child = std::move(pending.back());
            pending.pop_back();
            auto it = parents.find(child);
            if (it == parents.end())
                continue;
            for (auto const &parent : it->second)
                if (found.insert(parent).second)
                    pending.push_back(parent);
        }
        return found;
    }
};
} // namespace worldgen_rules
