#pragma once
#include "../Noise.h"
#include "../Surface.h"
#include <limits>
#include <span>

namespace nativegen::features {

// A frozen overflow recipe supplies columns in signed game coordinates.
// Decode their local positions once. Each writer then visits its own chunk.
class LavaFlows {
    struct Column {
        int local, bed, top, clear;
        bool source;
    };
    struct Reservoir {
        double x, z, radius;
        int level;
    };
    std::unordered_map<uint64_t, std::vector<Column>> columns;
    std::unordered_map<uint64_t, std::vector<Reservoir>> reservoirs;
    int height;

    void addReservoir(J const &data) {
        Reservoir r{data.at(0), data.at(1), data.at(2), data.at(3)};
        constexpr double limit = std::numeric_limits<int>::max();
        if (!std::isfinite(r.x) || !std::isfinite(r.z) || !std::isfinite(r.radius) || r.radius < 1 ||
            r.radius > 160 || r.level < 32 || r.level > 300 || std::abs(r.x) + r.radius > limit ||
            std::abs(r.z) + r.radius > limit)
            throw std::runtime_error("Invalid lava reservoir");
        int minX = int(std::floor((r.x - r.radius) / 16)), maxX = int(std::floor((r.x + r.radius) / 16));
        int minZ = int(std::floor((r.z - r.radius) / 16)), maxZ = int(std::floor((r.z + r.radius) / 16));
        for (int cz = minZ; cz <= maxZ; ++cz)
            for (int cx = minX; cx <= maxX; ++cx)
                reservoirs[key2(cx, cz)].push_back(r);
    }

    template <class Sample> static void validatePool(J const &flow, Sample &surfaceAt) {
        auto const &inlet = flow.at("path").at(0);
        auto const &anchor = flow.at("poolAnchor");
        int x = anchor.at(0), z = anchor.at(1);
        auto dx = int64_t(inlet.at(0).get<int>()) - x, dz = int64_t(inlet.at(1).get<int>()) - z;
        if (std::abs(dx) + std::abs(dz) != 1)
            throw std::runtime_error("Overflow inlet does not touch pool");
        if (x > std::numeric_limits<int>::max() - 32768 || z > std::numeric_limits<int>::max() - 32768)
            throw std::runtime_error("Overflow has no natural pool source");
        auto s = surfaceAt(x + 32768, z + 32768);
        if (s.lava != anchor.at(2).get<int>() || s.height >= s.lava || flow.contains("source") ||
            flow.contains("reservoir"))
            throw std::runtime_error("Overflow has no natural pool source");
    }

  public:
    template <class Sample>
    LavaFlows(J const &package, uint32_t seed, int generatedHeight, Sample &&surfaceAt)
        : height(generatedHeight) {
        auto const &format = package.at("algorithm");
        bool reservoir = format == "volcanic-overflows-v2", vent = format == "volcanic-overflows-v3";
        bool natural = format == "volcanic-overflows-v4", shallow = reservoir || vent || natural;
        if ((!shallow && format != "volcanic-overflows-v1") || package.at("seed") != seed ||
            package.at("flows").size() > 32)
            throw std::runtime_error("Invalid lava flow package");
        size_t count = 0;
        for (auto const &flow : package.at("flows")) {
            if (reservoir)
                addReservoir(flow.at("reservoir"));
            if (natural)
                validatePool(flow, surfaceAt);
            for (auto const &row : flow.at("columns")) {
                int x = row.at(0), z = row.at(1), bed = row.at(2), top = row.at(3), clear = row.at(4);
                if (++count > 100000 || bed < 32 || top <= bed || top > 300 || clear > 310 || clear < top ||
                    clear - bed > 100 || clear > height - 65)
                    throw std::runtime_error("Invalid lava column");
                if (shallow && (row.size() != 6 || int64_t(row.at(5).get<int>()) - bed > 2 ||
                                row.at(5).get<int>() < bed))
                    throw std::runtime_error("Deep lava trench rejected");
                if (natural && top > flow.at("poolAnchor").at(2).get<int>())
                    throw std::runtime_error("Overflow rises above natural pool");
                bool source = vent && x == flow.at("source").at(0).get<int>() &&
                              z == flow.at("source").at(1).get<int>();
                int cx = int(std::floor(x / 16.)), cz = int(std::floor(z / 16.));
                int local = (z - cz * 16) * 16 + (x - cx * 16);
                columns[key2(cx, cz)].push_back({local, bed, top, clear, source});
            }
        }
    }

    void write(int cx, int cz, std::span<uint16_t> blocks, std::span<Surface const, 256> surfaces) const {
        if (columns.empty() && reservoirs.empty())
            return;
        auto key = key2(cx, cz);
        auto pools = reservoirs.find(key);
        auto rows = columns.find(key);
        if (pools == reservoirs.end() && rows == columns.end())
            return;
        if (blocks.size() != 256u * height)
            throw std::invalid_argument("Invalid lava chunk height");
        if (pools != reservoirs.end()) {
            for (auto const &r : pools->second) {
                for (int i = 0; i < 256; ++i) {
                    auto const &s = surfaces[i];
                    double dx = cx * 16 + i % 16 - r.x, dz = cz * 16 + i / 16 - r.z;
                    if (dx * dx + dz * dz > r.radius * r.radius || s.volcanic < .99 || s.lava == -32768 ||
                        s.height >= r.level || s.lava >= r.level)
                        continue;
                    auto *col = blocks.data() + i * height;
                    for (int y = std::max({-64, s.height + 1, s.lava + 1}); y <= r.level; ++y) {
                        if (col[y + 64] == 0 || col[y + 64] == 43 || col[y + 64] == 145)
                            col[y + 64] = 43;
                    }
                }
            }
        }
        if (rows == columns.end())
            return;
        for (auto const &c : rows->second) {
            auto *col = blocks.data() + c.local * height;
            col[c.bed + 64] = 45;
            for (int y = c.bed + 1; y <= c.clear; ++y)
                col[y + 64] = uint16_t(y <= c.top ? 145 : 0);
            if (c.source)
                col[c.bed + 65] = 43;
        }
    }
};
} // namespace nativegen::features
