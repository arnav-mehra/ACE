#include "engine.hpp"

#include <charconv>
#include <chrono>
#include <iostream>
#include <string_view>

namespace {
constexpr const char* positions[] = {
    "startpos",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"
};

int fixed_depth(std::string_view arg) {
    U16 depth = 0;
    const auto end = arg.data() + arg.size();
    const auto [next, error] = std::from_chars(arg.data(), end, depth);
    if (error != std::errc{} || next != end || depth == 0 || depth > MAX_DEPTH) {
        std::cerr << "Usage: bench [depth 1-" << MAX_DEPTH << "]\n";
        return 1;
    }

    using Clock = std::chrono::steady_clock;
    std::cout << "position,depth,move,score,nodes,ms,tt_hits,tt_cutoffs,pvs_researches\n";
    int index = 0;
    for (const auto* fen : positions) {
        Engine engine;
        if (!engine.set_position(fen)) {
            std::cerr << "Invalid benchmark position: " << fen << '\n';
            return 1;
        }
        ++index;
        U16 completed = 0;
        const auto start = Clock::now();
        auto result = engine.search(depth, 900, 0, [&](U16 d, MoveScore) { completed = d; });
        const std::chrono::duration<double, std::milli> elapsed = Clock::now() - start;
        if (completed != depth) {
            std::cerr << "Position " << index << " stopped at depth " << completed << '\n';
            return 1;
        }
        const auto stats = engine.stats();
        std::cout << index << ',' << depth << ',' << result.move.to_string() << ','
                  << result.score << ',' << stats.negamax_nodes + stats.quiesce_nodes
                  << ',' << elapsed.count() << ',' << stats.tt_hits << ',' << stats.tt_cutoffs
                  << ',' << stats.pvs_researches << '\n';
    }
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    if (argc > 1) return fixed_depth(argc == 2 ? argv[1] : "");
    {
        // Warm caches without adding untimed work to the suite counters.
        Engine warmup;
        if (!warmup.set_position("8/4r3/p3r3/P2bBkp1/1P6/2P3Pp/4R2P/4R1K1 w - - 7 49")) return 1;
        const auto result = warmup.search(10);
        std::cout << "info string: " << result.score << "\n";
    }

    Engine engine;
    constexpr U16 depth = 9;
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    int index = 0;
    for (const auto* fen : positions) {
        ++index;
        if (!engine.set_position(fen)) {
            std::cerr << "Invalid benchmark position: " << fen << '\n';
            return 1;
        }
        U16 completed = 0;
        engine.search(depth, 900, 0, [&](U16 d, MoveScore) { completed = d; });
        if (completed != depth) {
            std::cerr << "Position " << index << " stopped at depth " << completed << '\n';
            return 1;
        }
    }
    const std::chrono::duration<double> elapsed = Clock::now() - start;
    std::cout << "TIME: " << elapsed.count() << " s\n";

    U64 num = 0, den = 0;
    const auto stats = engine.stats();
    for (int i = 0; i <= depth; i++) {
        if (i != depth) num += stats.node_depth_hist[i];
        if (i != 0) den += stats.node_depth_hist[i];
    }
    std::cout << "\nnodes:\t" << (stats.negamax_nodes + stats.quiesce_nodes)
              << "\nbf:\t" << (num + 0.0) / (den + 0.0)
              << "\n";

    std::cout << "\nPVS re-searches:\t" << stats.pvs_researches << "\n";

    std::cout << "\nNull Move Searches:\t" << stats.null_searches
              << "\nNull Move Hits:\t" << stats.null_cutoffs
              << "\n";

    std::cout << "\nkiller hits:\t"   << stats.killer_hits
              << "\nkiller misses:\t" << stats.killer_misses
              << "\nkiller hitrate:\t"  << (stats.killer_hits + 0.0) / (stats.killer_hits + stats.killer_misses + 0.0)
              << "\n";

    std::cout << "\ntt hits:\t"     << stats.tt_hits
              << "\ntt misses:\t"   << stats.tt_misses
              << "\ntt cutoffs:\t"  << stats.tt_cutoffs
              << "\ntt hitrate:\t"   << (stats.tt_hits ? double(stats.tt_hits) / (stats.tt_hits + stats.tt_misses) : 0.0);
}
