#pragma once

#include "core/move.hpp"
#include "parameters.hpp"
#include <algorithm>
#include <array>

struct KillerTable {
    static constexpr int max_slots = 4;
    U64 hits = 0;
    U64 misses = 0;

    std::array<std::array<U32, max_slots>, MAX_DEPTH + 1> killers{};
    U32 history[2][NUM_SQUARES][NUM_SQUARES] = {};

    bool contains(Move& m, U16 depth, int slots) const {
        const U32 target = m.get_masked();
        for (int i = 0; i < slots; ++i)
            if (killers[depth][i] == target) return true;
        return false;
    }

    bool has_quiet(Move& m, U16 depth, const Parameters& p) {
        if (!p.killers) return false;
        const bool hit = contains(m, depth, p.killer_slots);
        if (hit) ++hits;
        else ++misses;
        return hit;
    }

    void add_move(bool turn, Move& m, U16 depth, const Parameters& p) {
        if (m.get_capture() != Piece::NA) return;
        // Keep duplicate suppression independent of the killer ordering switch.
        if (contains(m, depth, p.killer_slots)) return;
        if (p.history) {
            U32 bonus = depth;
            if (p.history_power >= 2) bonus *= depth;
            if (p.history_power >= 3) bonus *= depth;
            auto& value = history[turn][m.get_from()][m.get_to()];
            value = std::min(value + bonus, U32(p.quiet_cap));
        }
        for (int i = p.killer_slots - 1; i >= 1; --i)
            killers[depth][i] = killers[depth][i - 1];
        killers[depth][0] = m.get_masked();
    }

    void clear_cells() {
        killers = {};
        for (auto& color : history)
            for (auto& row : color)
                for (auto& value : row) value = 0;
    }
};
