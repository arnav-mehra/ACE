#pragma once

#include "search/search.hpp"
#include <string>
#include <string_view>

class Engine {
public:
    explicit Engine(const Parameters& settings = {});
    const Parameters& parameters() const { return searcher.parameters(); }
    I16 evaluate() const { return searcher.evaluate(position, ctx, white); }

    bool set_position(const std::string& fen);
    bool play(std::string_view notation);
    MoveList moves();
    MoveScore search(U16 depth, double time_left = 900.0, double increment = 0.0,
                     const SearchReport& report = {});

    MoveScore search(SearchLimits limits, const SearchReport& report = {});

    bool white_to_move() const { return white; }
    const Board& board() const { return position; }
    const Context& context() const { return ctx; }
    SearchStats stats() const { return searcher.stats(); }
    U64 nodes_searched() const { return searcher.nodes_searched(); }

private:
    Board position;
    Context ctx;
    bool white = true;
    Search searcher;
};
