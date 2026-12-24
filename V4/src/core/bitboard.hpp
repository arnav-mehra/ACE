#pragma once

#include "types.hpp"
#include <bit>

// Index of next square / number of trailing zeros.
U32 lsb(U64 b) {
    return std::countr_zero(b);
}

// Remove and return the least significant set bit.
Square pop_lsb(U64 &b) {
    Square sq = lsb(b);
    b &= b - 1;
    return sq;
}

// Number of occupied squares.
inline int pop_count(U64 b) {
    return std::popcount(b);
}

template<int sh>
U64 shift(U64 bb) {
    if constexpr (sh > 0) return bb << sh;
    else                  return bb >> (-sh);
}