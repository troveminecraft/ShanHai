#include "runtime/StructureTemplateSources.h"
#include "runtime/StructureTemplateWarmup.h"
#include <barrier>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

namespace {
namespace fs = std::filesystem;
namespace sources = terrain_runtime::structure_templates;
using terrain_runtime::StructureTemplateWarmup;
using terrain_runtime::TemplateGroup;

void check(bool ok, char const* message) {
    if (!ok) throw std::runtime_error(message);
}
template<class F> void expectError(char const* message, F&& operation) {
    try { operation(); }
    catch (std::runtime_error const& failure) {
        if (failure.what() == std::string_view(message)) return;
        throw;
    }
    throw std::runtime_error(std::string("expected error: ") + message);
}

std::string indexBytes(std::vector<std::string> const& names) {
    std::string bytes(16 + names.size() * 256, '\0');
    auto count = static_cast<std::uint32_t>(names.size());
    std::memcpy(bytes.data() + 8, &count, sizeof(count));
    for (std::size_t i = 0; i < names.size(); ++i) {
        auto offset = 16 + i * 256;
        bytes[offset] = static_cast<char>(names[i].size());
        bytes.replace(offset + 1, names[i].size(), names[i]);
    }
    return bytes;
}
void write(fs::path const& path, std::string const& bytes) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

void sourcePolicies(fs::path const& vanilla) {
    auto structures = vanilla / "__brarchive/structures";
    auto houses = structures / "village/plains/houses.brarchive";
    fs::create_directories(houses.parent_path());
    write(houses, indexBytes({"second.nbt", "ignored/path.txt", "first.nbt", "not.NBT"}));
    write(houses.parent_path() / "other.bin", "not an archive");
    std::vector<std::string> names;
    auto visit = [&](std::string const& name) { names.push_back(name); };
    sources::visitVillageTemplates(vanilla, visit);
    check(names == std::vector<std::string>{"village/plains/houses/second", "village/plains/houses/first"},
          "village path, record order or non-NBT filter changed");

    write(houses, indexBytes({}));
    expectError("Village native templates missing", [&] { sources::visitVillageTemplates(vanilla, visit); });
    write(houses, indexBytes(std::vector<std::string>(512, "ok.nbt")));
    names.clear();
    sources::visitVillageTemplates(vanilla, visit);
    check(names.size() == 512, "village record cap rejected a complete index");
    write(houses, indexBytes(std::vector<std::string>(513, "ok.nbt")));
    expectError("Village archive index mismatch", [&] { sources::visitVillageTemplates(vanilla, visit); });
    auto damaged = indexBytes({"first.nbt"});
    damaged[16] = static_cast<char>(128);
    write(houses, damaged);
    expectError("Village archive name invalid", [&] { sources::visitVillageTemplates(vanilla, visit); });

    auto mansion = structures / "mansion.brarchive";
    auto mansionNames = [&] { sources::mansionArchive(vanilla).visit("mansion", visit); };
    expectError("Mansion archive index unavailable", mansionNames);
    write(mansion, indexBytes({}));
    expectError("Mansion archive index version mismatch", mansionNames);
    write(mansion, indexBytes({"room.nbt", "notes.txt"}));
    names.clear();
    expectError("Mansion archive entry invalid", mansionNames);
    check(names == std::vector<std::string>{"mansion/room"}, "native calls preceding a bad record changed");
    write(mansion, indexBytes(std::vector<std::string>(256, "room.nbt")));
    names.clear();
    mansionNames();
    check(names.size() == 256, "mansion record cap rejected a complete index");
    write(mansion, indexBytes(std::vector<std::string>(257, "room.nbt")));
    expectError("Mansion archive index version mismatch", mansionNames);
    auto shortRecord = indexBytes({"room.nbt"});
    shortRecord.pop_back();
    write(mansion, shortRecord);
    expectError("Mansion archive index version mismatch", mansionNames);

    names.clear();
    sources::visitFossilTemplates(visit);
    check(names == std::vector<std::string>{"fossils/fossil_skull_01", "fossils/fossil_skull_02",
        "fossils/fossil_skull_03", "fossils/fossil_skull_04", "fossils/fossil_spine_01", "fossils/fossil_spine_02",
        "fossils/fossil_spine_03", "fossils/fossil_spine_04"}, "fossil template identities or order changed");
}

void failedLoadAndWorldReload(fs::path const& vanilla) {
    auto houses = vanilla / "__brarchive/structures/village/plains/houses.brarchive";
    write(houses, indexBytes({"valid.nbt", "invalid/name.nbt"}));
    struct Stage {
        bool held = false;
        unsigned locks = 0;
        void lock() { check(!held, "recursive stage lock"); held = true; ++locks; }
        void unlock() { held = false; }
    } stage;
    StructureTemplateWarmup first, second;
    std::vector<std::string> loaded;
    bool eligible = false;
    auto caller = std::this_thread::get_id();
    auto warm = [&](auto& state, bool failReport = false) {
        state.warm(TemplateGroup::Village, stage, [&] {
            check(!stage.held, "world check acquired the stage lock"); return eligible;
        }, [&] {
            sources::visitVillageTemplates(vanilla, [&](auto const& name) {
                check(stage.held && caller == std::this_thread::get_id(), "native load escaped its lock or thread");
                loaded.push_back(name);
            });
            return loaded.size();
        }, [&](std::size_t count) {
            check(stage.held && state.ready(TemplateGroup::Village) && count == loaded.size(),
                  "successful load was not published before diagnostics under stage lock");
            if (failReport) throw std::runtime_error("diagnostic");
        });
    };
    warm(first);
    check(stage.locks == 0 && loaded.empty(), "unbound world accessed native templates");
    eligible = true;
    expectError("Village archive entry invalid", [&] { warm(first); });
    check(!stage.held && !first.ready(TemplateGroup::Village) && loaded.size() == 1,
          "partial load was swallowed, retried internally or committed");
    write(houses, indexBytes({"valid.nbt", "corrected.nbt"}));
    expectError("diagnostic", [&] { warm(first, true); });
    warm(first);
    check(stage.locks == 2 && loaded.size() == 3 && !second.ready(TemplateGroup::Village),
          "published group reloaded after report failure or escaped its original world");
    warm(second);
    check(loaded.size() == 5 && !second.ready(TemplateGroup::Fossil), "worlds or groups shared readiness");
    first.clearAfterDrain(TemplateGroup::Village);
    check(!first.ready(TemplateGroup::Village) && second.ready(TemplateGroup::Village),
          "release affected another world");
    warm(first);
    check(loaded.size() == 7 && !first.ready(TemplateGroup::Mansion),
          "same-name reload did not warm the newly bound manager");
}

void simultaneousChecks() {
    StructureTemplateWarmup state;
    struct Stage {
        std::barrier<> both{2};
        std::mutex mutex;
        void lock() { both.arrive_and_wait(); mutex.lock(); }
        void unlock() { mutex.unlock(); }
    } stage;
    unsigned loads = 0, reports = 0;
    auto call = [&] {
        state.warm(TemplateGroup::Fossil, stage, [] { return true; },
                   [&] { return ++loads; }, [&](unsigned) { ++reports; });
    };
    std::thread first(call), second(call);
    first.join(); second.join();
    check(loads == 1 && reports == 1 && state.ready(TemplateGroup::Fossil),
          "two cold checks loaded the same group twice");
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        if (argc != 2) throw std::runtime_error("expected a test output directory");
        auto output = fs::path(argv[1]);
        fs::create_directories(output);
        auto vanilla = output / ("vanilla-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        check(fs::create_directory(vanilla), "could not create isolated archive fixture");
        sourcePolicies(vanilla);
        failedLoadAndWorldReload(vanilla);
        simultaneousChecks();
        std::cout << "template archive policy, native load order, retry, diagnostics and world reload passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
