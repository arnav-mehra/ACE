#pragma once

#include "core/move.hpp"

#include <array>

// Move DS: [-----SC-----|CAPT|FLAG|-FROM-|--TO--]

constexpr bool USE_KILLER_TABLE = true;

namespace KillerTable {
    constexpr size_t SLOTS = 2;

    inline U64 hits = 0;
    inline U64 fill = 0;
    inline U64 misses = 0;
    inline U64 calls = 0;

    inline U32 killers[MAX_DEPTH][SLOTS] = {};
    inline U32 history[2][NUM_SQUARES][NUM_SQUARES] = {};

    inline bool has_move(Move& m, U16 depth) {
        if constexpr (!USE_KILLER_TABLE) return false;

        U32 target = m.get_masked();
        bool is_hit = false;
        for (int i = 0; i < SLOTS; i++) {
            is_hit |= (killers[depth][i] == target);
        }

        hits += is_hit;
        misses += !is_hit;
        return is_hit;
    }

    inline bool has_quiet(Move& m, U16 depth) {
        return has_move(m, depth);
    }

    inline void add_move(bool turn, Move& m, U16 depth) {
        if constexpr (!USE_KILLER_TABLE) return;

        if (m.get_capture() != Piece::NA) return;
        if (has_move(m, depth)) return;

        history[turn][m.get_from()][m.get_to()] += depth * depth;

        for (int i = SLOTS - 1; i >= 1; i--) {
            killers[depth][i] = killers[depth][i - 1];
        }
        killers[depth][0] = m.get_masked();
    }

    inline void clear_cells() {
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
