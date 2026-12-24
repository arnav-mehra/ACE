#include "search.hpp"

#include "eval/evaluate.hpp"
#include "order.hpp"

#include <algorithm>
#include <limits>
#include <chrono>
#include <future>

namespace {
constexpr int SCORE_INF = std::numeric_limits<I16>::max();
constexpr U16 NULL_DEPTH_REDUCTION = 3;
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

template MoveScore Search::run<White>(Board&, Context&, U16, double, double, const SearchReport&);
template MoveScore Search::run<Black>(Board&, Context&, U16, double, double, const SearchReport&);
