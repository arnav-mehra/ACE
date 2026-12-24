#pragma once

#include "position/board.hpp"
#include "eval/evaluate.hpp"
#include "tt.hpp"
#include "order.hpp"
#include <algorithm>
#include <unordered_set>
#include <atomic>

#include <limits>

constexpr int SCORE_INF = std::numeric_limits<I16>::max();

namespace Search {

    inline void clear_tables() {
        TranspositionTable::clear_cells();
        KillerTable::clear_cells();
    }

    // constants

    constexpr U16 NULL_DEPTH_REDUCTION = 3;

    // stats

    inline U64 node_depth_hist[MAX_DEPTH] = {};
    inline U64 quiesce_nodes = 0;
    inline U64 negamax_nodes = 0;
    inline U64 null_cutoffs = 0;
    inline U64 null_searches = 0;

    // search

    inline bool in_null_search = false;
    inline std::atomic<bool> stop_search = false;

    template<class Color>
    MoveScore search(
        Board& b,
        Context& ctx,
        U16 depth,
        double time_left = 900.0,
        double increment = 0.0
    );

    // mini-max searches

    template<class Color>
    MoveScore nega_max(
        Board& b,
        Context& ctx,
        U16 depth,
        I16 alpha,
        I16 beta
    );

    template<class Color>
    MoveScore nega_scout(
        Board& b,
        Context& ctx,
        U16 depth,
        I16 alpha,
        I16 beta
    );

    template<class Color>
    I16 quiesce(
        Board& b,
        Context& ctx,
        I16 alpha,
        I16 beta
    );
};
