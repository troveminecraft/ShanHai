#pragma once
#include <array>
#include <filesystem>
#include <fstream>
#include <stdexcept>
namespace client::savegate {
using Version = std::array<int,5>;
inline constexpr Version minimum{1,26,60,0,0};
inline constexpr Version gated{100,26,60,0,0};
inline constexpr char key[]="MinimumCompatibleClientVersion";
inline constexpr char marker[]="peakarma:save_gate_2660";
inline constexpr char optIn[]="karma/save-gate-2660";

// Called only after the engine has initialized a verified 512-height world.
// Publish only complete files. A crash before rename leaves a disposable
// staging file, never a partial marker or a partial rollback header.
inline void publish(std::filesystem::path const &dest, std::filesystem::path const &source={}) {
    namespace fs=std::filesystem;
    auto tmp=dest;
    tmp+=".0422.tmp";
    if (fs::is_symlink(tmp) || fs::is_symlink(dest)) throw std::runtime_error("Unsafe gate path");
    if (fs::exists(dest)) {
        if (!fs::is_regular_file(dest) || !fs::file_size(dest)) throw std::runtime_error("Invalid gate backup");
        return;
    }
    if (fs::exists(tmp)) {
        if (!fs::is_regular_file(tmp)) throw std::runtime_error("Invalid staging path");
        fs::remove(tmp);
    }
    if (source.empty()) {
        std::ofstream out(tmp,std::ios::binary);
        out<<marker;
        out.close();
        if (!out) throw std::runtime_error("Cannot persist gate marker");
    } else {
        fs::copy_file(source,tmp);
        if (!fs::file_size(tmp) || fs::file_size(tmp)!=fs::file_size(source))
            throw std::runtime_error("Incomplete gate backup");
    }
    fs::rename(tmp,dest);
}
inline bool prepare(std::filesystem::path const &root, bool fresh) {
    namespace fs=std::filesystem;
    auto path=root/optIn;
    if (!fs::is_directory(root/"karma") || fs::is_symlink(root/"karma") || fs::is_symlink(path))
        return false;
    if (!fs::exists(path)) {
        if (!fresh && !fs::is_regular_file(root/"level.dat")) return false;
        for (auto name : {"level.dat","level.dat_old"}) {
            auto src=root/name;
            if (fs::is_symlink(src)) return false;
            if (fs::is_regular_file(src))
                publish(root/"karma"/(std::string(name)+".before-gate"),src);
        }
        publish(path);
    }
    std::ifstream in(path);
    std::string token;
    return bool(in>>token) && token==marker;
}
}
