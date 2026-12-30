#pragma once

#include "position/board.hpp"
#include "eval/pesto.hpp"
#include "eval/network.hpp"
#include "history.hpp"
#include "tt.hpp"
#include "score.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <limits>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

class RootMoveOrder;

using SearchReport = std::function<void(U16 depth, MoveScore result)>;

enum class SearchMode { AlphaBeta, PVS };

struct SearchLimits {
    U16 depth = MAX_DEPTH;
    std::optional<double> seconds;
    std::stop_token stop{};
    U64 nodes = std::numeric_limits<U64>::max();
    bool mate_search = false;
    std::optional<std::vector<std::string>> root_moves;

    // Optional cooperative yield at the same interval as deadline checks.
    void (*on_poll)() = nullptr;

    // Only real game clocks may extend or shorten the normal move budget.
    std::optional<double> clock_target;

    void set_clock(const Parameters& params, double remaining, double increment, int moves = 0) {
        seconds = params.budget(remaining, increment, moves);
        clock_target.reset();
        if (params.adaptive_time && !mate_search) {
            clock_target = seconds;
            // Under time pressure a large increment can consume the whole
            // remaining clock before the GUI receives our move.
            const double cap = std::min(params.spendable(remaining), remaining * 0.5);
            seconds = std::min(cap, *clock_target * params.hard_time_percent / 100);
        }
    }

    static double clock_budget(double remaining, double increment, int moves = 0) {
        static const Parameters defaults;
        return defaults.budget(remaining, increment, moves);
    }
};

struct SearchStats {
    std::array<U64, MAX_DEPTH + 1> node_depth_hist{};
    U64 quiesce_nodes = 0;
    U64 qsee_prunes = 0;
    U64 negamax_nodes = 0;
    U64 lmr_reductions = 0;
    U64 lmr_researches = 0;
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
    explicit Search(const Parameters& settings = {});
    explicit Search(bool use_tt, SearchMode mode = SearchMode::PVS);
    const Parameters& parameters() const { return params; }
    I16 evaluate(const Board& board, const Context& ctx, bool white) const {
        return params.neural_eval ? neural_cache.uncached(board, ctx, white) : evaluation.eval(board);
    }

    void clear_tables();
    SearchStats stats() const;
    U64 nodes_searched() const { return visited; }

    template<class Color>
    MoveScore run(Board& board, Context& ctx, U16 depth,
                  double time_left = 900.0, double increment = 0.0,
                  const SearchReport& report = {}) {
        return run<Color>(board, ctx, {depth, params.budget(time_left, increment)}, report);
    }

    template<class Color>
    MoveScore run(Board&, Context&, SearchLimits, const SearchReport& report = {});

private:
    Parameters params;
    PeSTOs::Tables evaluation;
    Neural::Cache neural_cache;

    I16 evaluate_node(const Board& board, const Context& ctx, bool white) {
        return params.neural_eval ? neural_cache.evaluate(board, ctx, white) : evaluation.eval(board);
    }

    KillerTable killers;
    TranspositionTable tt;
    SearchStats counters;
    bool in_null_search = false;
    bool mate_search = false;
    using Clock = std::chrono::steady_clock;
    std::optional<std::vector<std::string>> root_moves;
    Move fallback;
    Clock::time_point deadline;
    std::stop_token cancellation;
    bool stop_search = false;
    U64 visited = 0;
    U64 node_limit = 0;
    void (*on_poll)() = nullptr;
    bool should_stop();

    template<class Color>
    MoveScore nega_max(Board&, Context&, U16 depth, I16 alpha, I16 beta, int ply,
                       Move priority_move = {}, RootMoveOrder* root_order = nullptr);

    template<class Color>
    I16 quiesce(Board&, Context&, I16 alpha, I16 beta, int ply);
};
