#include "search.hpp"

#include "eval/evaluate.hpp"
#include "order.hpp"

#include <algorithm>
#include <limits>
#include <chrono>

namespace {
constexpr int SCORE_INF = std::numeric_limits<I16>::max();
constexpr U16 NULL_DEPTH_REDUCTION = 3;
}

double SearchLimits::clock_budget(double remaining, double increment, int moves_to_go) {
    // The increment only arrives after we play. Leave a small margin for the GUI.
    remaining = std::max(0.0, remaining);
    const double reserve = std::min(0.1, remaining * 0.05);
    const double target = remaining / std::max(1, moves_to_go) + 0.8 * std::max(0.0, increment);
    return std::min(target, remaining - reserve);
}

bool Search::should_stop() {
    // Avoid reading the clock on every node, including quiescence nodes.
    if (visited >= node_limit ||
        ((visited & 255) == 0 && (cancellation.stop_requested() || Clock::now() >= deadline))) {
        stop_search = true;
    }
    if (!stop_search) ++visited;
    return stop_search;
}

void Search::clear_tables() {
    tt.clear_cells();
    killers.clear_cells();
}

SearchStats Search::stats() const {
    auto result = counters;
    result.killer_hits = killers.hits;
    result.killer_misses = killers.misses;
    result.tt_hits = tt.hits;
    result.tt_misses = tt.misses;
    result.tt_cutoffs = tt.cutoffs;
    return result;
}

#include "quiesce.tpp"
#include "nega_max.tpp"
#include "timed_search.tpp"

template MoveScore Search::run<White>(Board&, Context&, SearchLimits, const SearchReport&);
template MoveScore Search::run<Black>(Board&, Context&, SearchLimits, const SearchReport&);
