#include "search.hpp"

#include "order.hpp"
#include "see.hpp"

#include <algorithm>
#include <limits>
#include <chrono>

namespace {
constexpr int SCORE_INF = std::numeric_limits<I16>::max();
}

Search::Search(const Parameters& settings)
    : params(settings), evaluation(params),
      neural_cache(params.neural_eval == 6 ? Neural::evaluate_q16_128 :
                   params.neural_eval == 5 ? Neural::evaluate_q16 :
                   params.neural_eval == 4 ? Neural::evaluate447 :
                   params.neural_eval == 3 ? Neural::evaluate208 :
                   params.neural_eval == 2 ? Neural::evaluate044 : Neural::evaluate),
      tt(params.tt, params.tt_bits) {
    params.validate();
}

Search::Search(bool use_tt, SearchMode mode) : Search([&] {
    Parameters p;
    p.tt = use_tt;
    p.pvs = mode == SearchMode::PVS;
    return p;
}()) {}

bool Search::should_stop() {
    // Avoid reading the clock on every node, including quiescence nodes.
    const bool poll = (visited & ((1U << params.poll_bits) - 1)) == 0;
    if (poll && on_poll) on_poll();
    if (visited >= node_limit || (poll && (cancellation.stop_requested() || Clock::now() >= deadline))) {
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
