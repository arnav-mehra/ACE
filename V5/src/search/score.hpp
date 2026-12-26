#pragma once

#include "core/types.hpp"
#include <cstdlib>

// Reserve a range above static evaluations and below the alpha-beta bounds.
// A loss moves closer to zero for each half-move from the root.
namespace Mate {
    constexpr I16 value = 32000;
    constexpr I16 threshold = 31000;

    constexpr I16 mated_at(int ply) {
        return static_cast<I16>(-value + ply);
    }

    inline bool is_mate(I16 score) {
        const int magnitude = std::abs(score);
        return magnitude >= threshold && magnitude <= value;
    }

    inline int plies(I16 score) {
        return value - std::abs(score);
    }

    // UCI counts moves by the mating side, signed from the root side's view.
    inline int moves(I16 score) {
        const int count = (plies(score) + 1) / 2;
        return score > 0 ? count : -count;
    }
}
