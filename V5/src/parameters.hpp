#pragma once

#include <iosfwd>
#include <string>

// All configurable values are integers. Switches use 0 and 1, weights use
// centipawns unless they only affect ordering. Piece order is P N B R Q K.
struct Parameters {
    int qsee = 1; // Prune losing captures in quiescence only.
    int null_move = 1;
    int null_min_depth = 3;
    int null_reduction = 3;
    int null_margin = -25;
    int null_nested = 1;
    int null_nested_offset = 20;

    int aspiration = 300;
    int aspiration_floor = 1;
    int aspiration_decay = 1;
    int lmr = 1;
    int lmr_first_move = 4;
    int lmr_reduction = 1;
    int lmr_extra_move = 12; // Zero disables the second threshold.
    int lmr_extra_depth = 4;
    int pvs = 1;
    int pvs_min_depth = 1;
    int full_window_moves = 1;
    int previous_best = 1;
    int root_node_order = 0;
    int tt = 1;
    static constexpr int default_tt_bits = 16;
    int tt_bits = default_tt_bits;

    int see_order = 1; // Defer losing captures in the main search.
    int killers = 1;
    int killer_slots = 2;
    int history = 1;
    int history_power = 2;
    int quiet_cap = 255;
    int killer_offset = -1;
    int capture_promotion_penalty = 100;
    int order[6] = {7, 29, 30, 46, 90, 120};
    int promotion[4] = {29, 30, 46, 90};

    int adaptive_time = 1;
    int stable_depths = 2;
    int score_drop_cp = 50;
    int stable_time_percent = 40;
    int normal_time_percent = 65;
    int changed_time_percent = 95;
    int drop_time_percent = 130;
    int hard_time_percent = 250;
    int moves_to_go = 20;
    int increment_percent = 80;
    int reserve_percent = 5;
    int reserve_ms = 100;
    int poll_bits = 8;

    int neural_eval = 6; // 0 PeSTO, 1 run 041, 2 run 044, 3 depth-4 E208, 4 E447 FP32, 5 E447 Q16, 6 run 077 Search Q16 (128x4)
    int phase[6] = {0, 1, 1, 2, 4, 0};
    int phase_max = 24;
    int material[2][6] = {{82, 337, 365, 477, 1025, 0}, {94, 281, 297, 512, 936, 0}};
    int squares[2][6][64];

    Parameters();
    static Parameters read(std::istream& input);
    static Parameters load(const std::string& path);
    void describe(std::ostream& out) const;
    void validate() const;
    double spendable(double remaining) const;
    int soft_percent(int consecutive, int drop_cp) const;
    double budget(double remaining, double increment, int moves = 0) const;
};
