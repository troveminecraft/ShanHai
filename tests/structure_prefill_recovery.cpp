#include "../src/runtime/StructurePrefillEdits.h"
#include "../src/rules/StructureStage.h"
#include <iostream>
#include <string>

namespace {
using Block = std::string_view;
using Cells = std::vector<Block const *>;
using Buffer = std::vector<uint16_t>;
using Edits = terrain_runtime::StructurePrefillEdits<Block>;
constexpr Block air = "minecraft:air", log = "minecraft:oak_log", leaves = "minecraft:oak_leaves";
constexpr Block snow = "minecraft:snow_layer", stone = "minecraft:stone", grass = "minecraft:grass_block";

void check(bool condition, char const *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
template <class Exception = std::runtime_error, class Action>
void rejects(Action action, char const *reason) {
    try {
        action();
    } catch (Exception const &) {
        return;
    }
    throw std::runtime_error(reason);
}

struct Fixture {
    unsigned height, generated;
    Cells original;
    Buffer before, groupA, groupB;

    Fixture(unsigned nativeHeight, unsigned generatedHeight)
        : height(nativeHeight), generated(generatedHeight), original(256 * height, &grass),
          before(256 * generated), groupA(before), groupB(before) {
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x) {
                for (int y = 8 + (z * 3 + x * 5) % 67; y < int(generated) - 3; y += 73) {
                    int kind = (x + z + y) % 4;
                    plant(x, y, z, kind == 0 ? 2 : 10,
                          kind == 0   ? stone
                          : kind == 1 ? grass
                                      : log,
                          (x + y) % 3 != 1, (z + y) % 3 != 1);
                    if (kind == 3) {
                        original[index(x, y + 1, z)] = &snow;
                        plant(x, y + 2, z, 10, leaves, true, true);
                    }
                }
            }
        plant(0, 0, 0, 10, log, true, true);
        plant(0, 4, 0, 10, log, true, true);
        plant(0, 5, 0, 10, snow, true, true);
        plant(15, generated - 1, 15, 10, log, true, true);
        if (height > generated)
            original[index(15, generated, 15)] = &snow;
    }
    size_t index(int x, int y, int z) const {
        return (x * 16 + z) * height + y;
    }
    void plant(int x, int y, int z, uint16_t id, Block const &actual, bool a, bool b) {
        auto i = size_t(z * 16 + x) * generated + y;
        before[i] = id;
        groupA[i] = a ? 0 : id;
        groupB[i] = b ? 0 : id;
        original[index(x, y, z)] = &actual;
    }
    auto lookup() const {
        return [this](int x, int y, int z) { return index(x, y, z); };
    }
    // The former in-place host loop provides the reference for virtual reads,
    // repeated groups, count and the last native layer above a short recipe.
    unsigned reference(Cells &cells, Buffer const &after, std::vector<Block> &reads) const {
        unsigned count = 0;
        auto name = [&](size_t position) {
            reads.push_back(*cells[position]);
            return reads.back();
        };
        worldgen_rules::visitVegetationReservations(
            before, after, [&](int x, int y, int z, int old, int reserved) {
                size_t i = index(x, y, z);
                if (!worldgen_rules::structureReservationRemoves(old, reserved, name(i)))
                    return;
                cells[i] = &air;
                ++count;
                if (y + 1 < int(height) && name(index(x, y + 1, z)) == snow) {
                    cells[index(x, y + 1, z)] = &air;
                    ++count;
                }
            });
        return count;
    }
};

struct Allocations {
    bool fail = false;
    size_t calls = 0, bytes = 0;
};
template <class T> struct InjectedAllocator {
    using value_type = T;
    Allocations *control;
    T *allocate(size_t n) {
        ++control->calls;
        control->bytes = n * sizeof(T);
        if (control->fail)
            throw std::bad_alloc();
        return std::allocator<T>{}.allocate(n);
    }
    void deallocate(T *memory, size_t n) noexcept {
        std::allocator<T>{}.deallocate(memory, n);
    }
    bool operator==(InjectedAllocator const &) const = default;
};
using ObservedEdits = terrain_runtime::StructurePrefillEdits<Block, InjectedAllocator<std::uint64_t>>;
auto nameOf = [](Block const &block) { return block; };

void equivalence(Fixture const &fixture) {
    Cells actual = fixture.original, expected = actual;
    Allocations memory;
    ObservedEdits plan(actual, fixture.height, &air, {&memory});
    std::vector<Block> oldReads, newReads;
    std::vector<unsigned> clears;
    unsigned total = 0, calls = 0, hints = 0;
    for (auto *group : {&fixture.groupA, &fixture.groupB, &fixture.groupA}) {
        auto previous = fixture.reference(expected, *group, oldReads);
        auto now = plan.plan(fixture.before, *group, fixture.lookup(), [&](Block const &block) {
            newReads.push_back(block);
            return block;
        });
        check(actual == fixture.original && previous == now, "group exposed edits or changed clear count");
        clears.push_back(now);
        total += now;
    }
    check(total > 60 && oldReads == newReads && clears[0] && clears[1] && !clears[2],
          "ordered reads or virtual air differ");
    check(memory.calls == 1 && memory.bytes == fixture.height * 32, "unexpected scratch allocation");
    plan.submit([&] { check(actual == fixture.original, "writes before final stage gate"); },
                [&] {
                    check(actual == expected && hints == 0, "native call saw incorrect volume or hint");
                    ++calls;
                },
                [&] {
                    check(calls == 1, "hint preceded native success");
                    ++hints;
                });
    check(calls == 1 && hints == 1, "missing native call or completion hint");
    check(actual[fixture.index(0, 0, 0)] == &log && actual[fixture.index(0, 5, 0)] == &air,
          "bottom or snow filtering");
    if (fixture.height > fixture.generated)
        check(actual[fixture.index(15, fixture.generated, 15)] == &air, "covered snow above short recipe");
    std::cout << "native=" << fixture.height << " generated=" << fixture.generated
              << " nameReads=" << oldReads.size() << " distinctClears=" << total
              << " scratchBytes=" << memory.bytes << '\n';
}

void failures(Fixture const &f) {
    Cells cells = f.original;
    auto path = f.lookup();
    auto stageOK = [] {};
    int nativeCalls = 0, hints = 0;
    auto native = [&] { ++nativeCalls; };
    auto hint = [&] { ++hints; };

    {
        Edits plan(cells, f.height, &air);
        plan.plan(f.before, f.groupA, path, nameOf);
        size_t seen = 0;
        rejects(
            [&] {
                plan.plan(f.before, f.groupB, path, [&](Block const &block) {
                    if (++seen == 3)
                        throw std::runtime_error("injected material lookup");
                    return block;
                });
            },
            "material failure not propagated");
        rejects<std::logic_error>([&] { plan.submit(stageOK, native, hint); },
                                  "failed second group was committed");
    }
    rejects(
        [&] {
            Edits plan(cells, f.height, &air);
            plan.plan(f.before, f.groupA, path, nameOf);
            throw std::runtime_error("later reservation worker failed");
        },
        "later group generator failure not propagated");
    {
        Edits plan(cells, f.height, &air);
        rejects(
            [&] {
                plan.plan(
                    f.before, f.groupA,
                    [&](int x, int y, int z) {
                        return x == 0 && y == 5 && z == 0 ? cells.size() : f.index(x, y, z);
                    },
                    nameOf);
            },
            "out-of-range snow pointer accepted");
    }
    for (int y : {4, 5}) {
        Cells malformed = cells;
        malformed[f.index(0, y, 0)] = nullptr;
        auto snapshot = malformed;
        Edits plan(malformed, f.height, &air);
        rejects([&] { plan.plan(f.before, f.groupA, path, nameOf); }, "missing native block accepted");
        check(malformed == snapshot, "invalid lookup changed native volume");
    }
    {
        Allocations memory{true};
        ObservedEdits plan(cells, f.height, &air, {&memory});
        check(plan.plan(f.before, f.before, path, nameOf) == 0 && memory.calls == 0, "empty diff allocated");
        rejects<std::bad_alloc>([&] { plan.plan(f.before, f.groupA, path, nameOf); }, "scratch failure lost");
        rejects<std::logic_error>([&] { plan.submit(stageOK, native, hint); },
                                  "allocation failure produced a hint");
        check(memory.calls == 1, "allocation failure retried");
    }
    {
        Edits plan(cells, f.height, &air);
        plan.plan(f.before, f.groupA, path, nameOf);
        rejects([&] { plan.submit([] { throw std::runtime_error("paused"); }, native, hint); },
                "paused stage accepted");
    }
    check(cells == f.original && nativeCalls == 0 && hints == 0, "failed preparation escaped scratch");
    {
        Edits plan(cells, f.height, &air);
        plan.plan(f.before, f.groupA, path, nameOf);
        bool changed = false;
        rejects(
            [&] {
                plan.submit(
                    stageOK,
                    [&] {
                        changed = cells != f.original;
                        native();
                        throw std::runtime_error("native failed after write");
                    },
                    hint);
            },
            "native failure swallowed");
        rejects<std::logic_error>([&] { plan.submit(stageOK, native, hint); }, "native retried");
        check(changed && cells != f.original && nativeCalls == 1 && hints == 0,
              "native failure was rolled back or accepted");
    }
    cells = f.original;
    {
        auto storage =
            terrain_runtime::prefillStorage(cells.data(), cells.data() + cells.size(), 16, f.height, 16, -64);
        Edits plan(storage, f.height, &air);
        plan.plan(f.before, f.groupA, path, nameOf);
        Cells expected = cells;
        std::vector<Block> reads;
        f.reference(expected, f.groupA, reads);
        plan.commitBuffer();
        check(cells == expected, "isolated memory-audit publication differs");
    }
    for (auto [begin, end] : {std::pair{cells.data() + 1, cells.data() + cells.size()},
                              std::pair{cells.data() + cells.size(), cells.data()},
                              std::pair{cells.data(), static_cast<Block const **>(nullptr)}})
        rejects([&] { terrain_runtime::prefillStorage(begin, end, 16, f.height, 16, -64); },
                "invalid native span accepted");
    rejects(
        [&] {
            terrain_runtime::prefillStorage(cells.data(), cells.data() + cells.size(), 15, f.height, 16, -64);
        },
        "invalid width accepted");
    rejects(
        [&] {
            terrain_runtime::prefillStorage(cells.data(), cells.data() + cells.size(), 16, f.height, 16, -63);
        },
        "invalid dimension bottom accepted");
    rejects(
        [&] { terrain_runtime::prefillStorage(cells.data(), cells.data() + cells.size(), 16, 512, 16, -64); },
        "unsupported native height accepted");
    rejects([&] { Edits plan(cells, f.height, nullptr); }, "missing air block accepted");
    rejects(
        [&] {
            Edits plan(cells, f.height, &air);
            plan.plan(f.before, std::span<uint16_t const>(f.groupA).subspan(1), path, nameOf);
        },
        "mismatched encoded buffers accepted");
    if (f.height == 384) {
        Buffer tooTall(256 * 576);
        Edits plan(cells, f.height, &air);
        rejects([&] { plan.plan(tooTall, tooTall, path, nameOf); }, "long recipe accepted in shorter volume");
    }
}

struct HintKey {
    int value;
    inline static bool failQueue = false;
    explicit HintKey(int key) : value(key) {}
    HintKey(HintKey const &) = default;
    HintKey(HintKey &&other) : value(other.value) {
        if (failQueue)
            throw std::bad_alloc();
    }
    HintKey &operator=(HintKey &&) = default;
    auto operator<=>(HintKey const &) const = default;
};
void hintFailure() {
    worldgen_rules::BoundedHints<HintKey, 2> hint;
    hint.insert(HintKey(1));
    hint.insert(HintKey(2));
    HintKey::failQueue = true;
    bool remembered = hint.tryInsert(HintKey(3));
    check(!remembered && hint.size() == 2 && !hint.contains(HintKey(3)), "failed queue created a false hint");
    HintKey::failQueue = false;
    check(hint.tryInsert(HintKey(3)) && !hint.contains(HintKey(1)) && hint.contains(HintKey(2)) &&
              hint.contains(HintKey(3)),
          "failed hint corrupted FIFO eviction");
}
} // namespace

int main() {
    try {
        for (auto [height, generated] : {std::pair{384u, 384u}, {576u, 576u}, {576u, 384u}}) {
            Fixture fixture(height, generated);
            equivalence(fixture);
            failures(fixture);
        }
        hintFailure();
        std::cout
            << "structure prefill recovery passed: ordered groups, native bounds, snow, injected failures, one native call\n";
    } catch (std::exception const &failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
