#include "engine.hpp"

#include <charconv>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string_view>

// One fresh position per line. Time only the engine, excluding FEN parsing
// and transport. Scores are always in White's frame, just like the dataset.
int main(int argc, char** argv) {
    try {
        if (argc < 2 || argc > 3)
            throw std::invalid_argument("Usage: tune_probe DEPTH|--list-params [profile.cfg]");
        const auto params = argc == 3 ? Parameters::load(argv[2]) : Parameters{};
        const std::string_view arg = argv[1];
        if (arg == "--list-params") {
            params.describe(std::cout);
            return 0;
        }
        SearchLimits limits;
        const auto end = arg.data() + arg.size();
        const auto [ptr, ec] = std::from_chars(arg.data(), end, limits.depth);
        if (ec != std::errc{} || ptr != end || limits.depth > MAX_DEPTH)
            throw std::invalid_argument("Depth must be in 0.." + std::to_string(MAX_DEPTH));

        Engine engine(params);
        using Clock = std::chrono::steady_clock;
        std::cout << "depth,white_cp,move,nodes,ns,nulls,cutoffs,tt_hits,researches\n";
        for (std::string fen; std::getline(std::cin, fen); ) {
            if (!engine.set_position(fen)) throw std::invalid_argument("Invalid FEN: " + fen);
            auto before = engine.stats();
            int completed = 0;
            MoveScore result{};
            const auto start = Clock::now();
            if (limits.depth == 0) {
                result.score = engine.evaluate();
            } else {
                result = engine.search(limits, [&](U16 depth, MoveScore) { completed = depth; });
                if (!engine.white_to_move()) result.score = -result.score;
            }
            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start);
            if (completed != limits.depth && !Mate::is_mate(result.score))
                throw std::runtime_error("Incomplete search: " + fen);
            const auto after = engine.stats();
            const auto nodes = after.negamax_nodes - before.negamax_nodes
                             + after.quiesce_nodes - before.quiesce_nodes;
            std::cout << completed << ',' << result.score << ','
                      << (result.move.get_raw() ? result.move.to_string() : "-") << ','
                      << nodes << ',' << elapsed.count() << ',' << after.null_searches - before.null_searches
                      << ',' << after.null_cutoffs - before.null_cutoffs << ',' << after.tt_hits - before.tt_hits
                      << ',' << after.pvs_researches - before.pvs_researches << '\n';
        }
        if (std::cin.bad()) throw std::runtime_error("Position read failed");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
