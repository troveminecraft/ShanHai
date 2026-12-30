#include "runtime/StructureVegetationState.h"
#include <fstream>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
void check(bool value, char const *why) {
    if (!value)
        throw std::runtime_error(why);
}
using Buffer = std::vector<uint16_t>;
using Pair = std::pair<Buffer, Buffer>;
using Results = std::vector<Pair>;
using State = terrain_runtime::StructureVegetationState;
}

int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("expected native-input.json");
        terrain_kernel::J recipe;
        std::ifstream(argv[1]) >> recipe;
        std::vector<std::pair<int, int>> chunks{{-32, -58}, {-31, -58}, {22, 177}};
        State::Areas a{{32768 - 530, 32768 - 960, 32768 - 480, 32768 - 900}};
        State::Areas b{{32768 + 330, 32768 + 2820, 32768 + 390, 32768 + 2890}};
        std::vector<State::Areas> groups{a, b, a};
        // Reference the original sequential host algorithm, including reservation
        // switches and the unchanged unreserved buffer for every comparison.
        std::vector<Results> expected;
        {
            auto context = std::make_shared<terrain_kernel::Context>();
            terrain_kernel::Field field(recipe, context);
            terrain_kernel::Generator normal(recipe, {}, true, &field);
            for (auto [x, z] : chunks) {
                auto before = normal.vegetationChunk(x, z);
                Results rows;
                for (auto const &areas : groups) {
                    terrain_kernel::Generator reserved(recipe, areas, true, &field, &normal);
                    rows.emplace_back(before, reserved.vegetationChunk(x, z));
                }
                expected.push_back(std::move(rows));
            }
        }
        State state;
        auto context = std::make_shared<terrain_kernel::Context>();
        auto run = [&] {
            std::vector<Results> result;
            auto caller = std::this_thread::get_id();
            for (auto [x, z] : chunks) {
                Results rows;
                auto count = state.filterChunk(recipe, context, x, z, groups,
                                               [&](auto const &before, auto const &after) {
                                                   check(std::this_thread::get_id() == caller,
                                                         "native writer moved to a different thread");
                                                   rows.emplace_back(before, after);
                                                   return 1u;
                                               });
                check(count == groups.size(), "reservation application count or order changed");
                result.push_back(std::move(rows));
            }
            return result;
        };
        auto first = std::async(std::launch::async, run);
        auto second = std::async(std::launch::async, run);
        check(first.get() == expected && second.get() == expected,
              "parallel workers changed vegetation buffers");
        check(state.metrics.jobs == chunks.size() * 2, "prefill work accounting changed");
        bool invoked = false;
        check(state.filterChunk(recipe, context, 0, 0, {},
                                [&](auto const &, auto const &) {
                                    invoked = true;
                                    return 1u;
                                }) == 0 &&
                  !invoked && state.metrics.jobs == chunks.size() * 2,
              "empty reservations unexpectedly allocated work");
        state.markFiltered(-1, 2);
        check(state.consumeFiltered(-1, 2) && !state.consumeFiltered(-1, 2),
              "completion hint was not one-use");
        state.markFiltered(4, -7, [] { throw std::runtime_error("diagnostic formatting failed"); });
        check(state.metrics.prefillDiagnosticFailures == 1 && state.consumeFiltered(4, -7),
              "optional diagnostics failed a completed native volume");
        state.markFiltered(9, -9);
        State::ReservationCache::Entry entry;
        entry.bounds = std::array{0, 0, 16, 16};
        state.reservationCache().put({-2, 0, 0}, entry);
        state.clearAfterDrain();
        check(!state.consumeFiltered(9, -9), "world close retained a completion hint");
        std::vector<State::Areas> cached;
        check(!state.reservationCache().get({{-2, 0, 0}}, 0, 0, cached),
              "world close retained a reservation");
        state.metrics.reset();
        check(state.metrics.prefillDiagnosticFailures == 0 && state.metrics.completionHintMisses == 0,
              "world activation retained prefill recovery counters");
        check(run() == expected && state.metrics.jobs == chunks.size(), "worker reset changed generation");
        state.clearAfterDrain();
        std::cout
            << "structure vegetation state matches sequential buffers and preserves native callback thread\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
