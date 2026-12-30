#pragma once
#include "../Noise.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <thread>

namespace nativegen::regional {
inline constexpr char Algorithm[] = "regional-drainage-v1";
inline uint64_t digest(std::string const &bytes) {
    uint64_t hash = 1469598103934665603ULL;
    for (unsigned char c : bytes) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    return hash;
}
// These files are derived from the frozen recipe. An unreadable or incomplete
// cache can be rebuilt. I/O never holds the world's in-memory plan lock.
inline std::optional<J> readPlanFile(std::filesystem::path const &path, std::string const &identity) {
    if (path.empty())
        return {};
    try {
        std::ifstream input(path);
        if (!input)
            return {};
        J saved;
        input >> saved;
        if (saved.at("identity") != identity || saved.at("algorithm") != Algorithm)
            return {};
        auto &plan = saved.at("plan");
        if (saved.at("checksum") != std::to_string(digest(plan.dump())))
            return {};
        return std::move(plan);
    } catch (std::bad_alloc const &) {
        throw;
    } catch (std::exception const &) {
        return {};
    }
}

inline void writePlanFile(std::filesystem::path const &path, std::string const &identity, J const &plan) {
    if (path.empty())
        return;
    std::filesystem::path pending;
    try {
        std::filesystem::create_directories(path.parent_path());
        static std::atomic_uint64_t serial = 0;
        auto suffix = "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                      "." + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) + "." +
                      std::to_string(serial++) + ".tmp";
        pending = path.native() + std::filesystem::path(suffix).native();
        // Serialize the immutable payload once for both the checksum and the
        // file. Keep the exact sorted JSON envelope used by older builds.
        std::string bytes = plan.dump();
        std::string header =
            J{{"algorithm", Algorithm}, {"checksum", std::to_string(digest(bytes))}, {"identity", identity}}
                .dump();
        header.pop_back();
        {
            std::ofstream output(pending);
            output << header << ",\"plan\":" << bytes << '}';
            output.close();
            if (!output)
                throw std::runtime_error("Regional cache write failed");
        }
        std::error_code ec;
        std::filesystem::rename(pending, path, ec);
        if (!ec)
            return;
    } catch (std::exception const &) {
        // Persistence is optional; a valid in-memory result remains usable.
    }
    if (!pending.empty()) {
        std::error_code ec;
        std::filesystem::remove(pending, ec);
    }
}
} // namespace nativegen::regional
