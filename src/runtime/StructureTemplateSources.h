#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace terrain_runtime::structure_templates {

enum class ArchiveKind { Village, Mansion };

// Vanilla .brarchive files index names with a 16-byte header and fixed
// 256-byte records. Keep the bytes in the index, not in a cross-world cache.
// Validate each name immediately before visiting it so a later bad record
// leaves the same earlier native loads as the existing adapter.
class ArchiveIndex {
    ArchiveKind kind;
    std::string bytes;
    std::uint32_t count{};

  public:
    ArchiveIndex(ArchiveKind family, std::filesystem::path const &path) : kind(family) {
        std::ifstream input(path, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
        bool village = kind == ArchiveKind::Village;
        if (bytes.size() < 16)
            throw std::runtime_error(village ? "Village archive unavailable"
                                             : "Mansion archive index unavailable");
        std::memcpy(&count, bytes.data() + 8, sizeof(count));
        if ((!village && count == 0) || count > (village ? 512u : 256u) ||
            bytes.size() != 16 + std::size_t(count) * 256)
            throw std::runtime_error(village ? "Village archive index mismatch"
                                             : "Mansion archive index version mismatch");
    }

    template <class Visit> void visit(std::string const &prefix, Visit &&visitor) const {
        constexpr std::string_view allowed =
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.";
        bool village = kind == ArchiveKind::Village;
        for (std::uint32_t i = 0; i < count; ++i) {
            auto offset = 16 + std::size_t(i) * 256;
            auto length = static_cast<std::uint8_t>(bytes[offset]);
            if (length == 0 || length >= 128)
                throw std::runtime_error(village ? "Village archive name invalid"
                                                 : "Mansion archive name invalid");
            std::string_view name(bytes.data() + offset + 1, length);
            if (village && !name.ends_with(".nbt"))
                continue;
            if (!name.ends_with(".nbt") || name.find_first_not_of(allowed) != std::string_view::npos)
                throw std::runtime_error(village ? "Village archive entry invalid"
                                                 : "Mansion archive entry invalid");
            std::string templateName = prefix + "/";
            templateName.append(name.substr(0, name.size() - 4));
            std::invoke(visitor, templateName);
        }
    }
};

template <class Visit> void visitVillageTemplates(std::filesystem::path const &vanilla, Visit &&visitor) {
    auto root = vanilla / "__brarchive/structures/village";
    bool visited = false;
    for (auto const &entry : std::filesystem::recursive_directory_iterator(root)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".brarchive")
            continue;
        ArchiveIndex archive(ArchiveKind::Village, entry.path());
        auto prefix =
            entry.path().lexically_relative(root.parent_path()).replace_extension().generic_string();
        archive.visit(prefix, [&](std::string const &name) {
            std::invoke(visitor, name);
            visited = true;
        });
    }
    if (!visited)
        throw std::runtime_error("Village native templates missing");
}

inline ArchiveIndex mansionArchive(std::filesystem::path const &vanilla) {
    return {ArchiveKind::Mansion, vanilla / "__brarchive/structures/mansion.brarchive"};
}

template <class Visit> void visitFossilTemplates(Visit &&visitor) {
    for (auto part : {"skull", "spine"})
        for (int i = 1; i <= 4; ++i)
            std::invoke(visitor, "fossils/fossil_" + std::string(part) + "_0" + std::to_string(i));
}

} // namespace terrain_runtime::structure_templates
