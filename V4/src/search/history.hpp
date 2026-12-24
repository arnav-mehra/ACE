#pragma once

#include "core/move.hpp"

#include <array>

// Move DS: [-----SC-----|CAPT|FLAG|-FROM-|--TO--]

constexpr bool USE_KILLER_TABLE = true;

struct KillerTable {
    static constexpr size_t SLOTS = 2;

    U64 hits = 0;
    U64 misses = 0;

    U32 killers[MAX_DEPTH + 1][SLOTS] = {};
    U32 history[2][NUM_SQUARES][NUM_SQUARES] = {};

    bool contains(Move& m, U16 depth) const {
        const U32 target = m.get_masked();
        for (auto slot : killers[depth]) {
            if (slot == target) return true;
        }
        return false;
    }

    bool has_quiet(Move& m, U16 depth) {
        if constexpr (!USE_KILLER_TABLE) return false;
        const bool hit = contains(m, depth);
        if (hit) ++hits;
        else ++misses;
        return hit;
    }

    void add_move(bool turn, Move& m, U16 depth) {
        if constexpr (!USE_KILLER_TABLE) return;

        if (m.get_capture() != Piece::NA) return;
        if (contains(m, depth)) return;

        history[turn][m.get_from()][m.get_to()] += depth * depth;

        for (int i = SLOTS - 1; i >= 1; i--) {
            killers[depth][i] = killers[depth][i - 1];
        }
        killers[depth][0] = m.get_masked();
    }

    void clear_cells() {
        for (auto& slots : killers) {
            slots[0] = 0U;
            slots[1] = 0U;
        }
        for (auto& x : history) {
            for (auto& y : x) {
                for (auto& z : y) {
                    z = 0U;
                }
            }
        }
    }
};
