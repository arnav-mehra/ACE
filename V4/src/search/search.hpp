#pragma once

#include "position/board.hpp"
#include "history.hpp"
#include "tt.hpp"
#include "score.hpp"

#include <array>
#include <atomic>
#include <functional>

using SearchReport = std::function<void(U16 depth, MoveScore result)>;

enum class SearchMode { AlphaBeta, PVS };

struct SearchStats {
    std::array<U64, MAX_DEPTH + 1> node_depth_hist{};
    U64 quiesce_nodes = 0;
    U64 negamax_nodes = 0;
    U64 pvs_researches = 0;
    U64 null_cutoffs = 0;
    U64 null_searches = 0;
    U64 killer_hits = 0;
    U64 killer_misses = 0;
    U64 tt_hits = 0;
    U64 tt_misses = 0;
    U64 tt_cutoffs = 0;
};

class Search {
public:
    explicit Search(bool use_tt = true, SearchMode mode = SearchMode::PVS)
        : tt(use_tt), mode(mode) {}

    void clear_tables();
    SearchStats stats() const;

    template<class Color>
    MoveScore run(Board& board, Context& ctx, U16 depth,
                  double time_left = 900.0, double increment = 0.0,
                  const SearchReport& report = {});

private:
    KillerTable killers;
    TranspositionTable tt;
    SearchMode mode;
    SearchStats counters;
    bool in_null_search = false;
    std::atomic<bool> stop_search = false;

    template<class Color>
    MoveScore nega_max(Board&, Context&, U16 depth, I16 alpha, I16 beta, int ply,
                       Move priority_move = {});

    template<class Color>
    I16 quiesce(Board&, Context&, I16 alpha, I16 beta, int ply);
};
