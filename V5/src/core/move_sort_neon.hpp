#pragma once

#include "move.hpp"
#include <arm_neon.h>
#include <cstring>
#include <span>
#include <type_traits>

// Each unsigned word includes the score and Move::operator>'s exact tie-break.
namespace PackedMoves {
    static_assert(sizeof(Move) == sizeof(U32) && std::is_trivially_copyable_v<Move>);
    using Vec = uint32x4_t;

    inline void compare_swap(Vec& a, Vec& b) {
        const Vec old = a;
        a = vmaxq_u32(old, b);
        b = vminq_u32(old, b);
    }

    // Split a bitonic sequence into descending halves, independently per lane.
    template<int N>
    [[gnu::always_inline]] inline void split(Vec* v) {
        if constexpr (N > 1) {
            for (int i = 0; i < N / 2; ++i) compare_swap(v[i], v[i + N / 2]);
            split<N / 2>(v);
            split<N / 2>(v + N / 2);
        }
    }

    template<int N>
    [[gnu::always_inline]] inline void merge(Vec* v) {
        for (int i = 0; i < N / 2; ++i) compare_swap(v[i], v[N - 1 - i]);
        split<N / 2>(v);
        split<N / 2>(v + N / 2);
    }

    template<int N>
    [[gnu::always_inline]] inline void sort_columns(Vec* v) {
        if constexpr (N > 1) {
            sort_columns<N / 2>(v);
            sort_columns<N / 2>(v + N / 2);
            merge<N>(v);
        }
    }

    // Merge adjacent sorted runs. Mirror the second run's lanes for the
    // first comparison, then finish the two smallest strides inside each vector.
    template<int N>
    [[gnu::always_inline]] inline void join(Vec* v) {
        for (int i = N / 2; i < N; ++i) {
            const auto a = vrev64q_u32(v[i]);
            v[i] = vextq_u32(a, a, 2);
        }
        merge<N>(v);
        for (int i = 0; i < N; ++i) {
            Vec a = v[i], b = vextq_u32(a, a, 2);
            a = vbslq_u32(Vec{~0u, ~0u, 0, 0}, vmaxq_u32(a, b), vminq_u32(a, b));
            b = vrev64q_u32(a);
            v[i] = vbslq_u32(Vec{~0u, 0, ~0u, 0}, vmaxq_u32(a, b), vminq_u32(a, b));
        }
    }

    template<int N>
    [[gnu::noinline]] inline void network_sort(std::span<Move> moves) {
        static_assert(N == 16 || N == 32 || N == 64);
        constexpr int rows = N / 4;
        // Zero is the smallest key. Padding stays at the end, and neither
        // copy touches storage outside the original subspan.
        Vec v[rows]{}, sorted[rows];
        std::memcpy(v, moves.data(), moves.size_bytes());
        sort_columns<rows>(v);
        // Transpose four rows at a time to turn columns into contiguous runs.
        for (int i = 0; i < rows; i += 4) {
            const Vec a = vtrn1q_u32(v[i], v[i + 1]), b = vtrn2q_u32(v[i], v[i + 1]);
            const Vec c = vtrn1q_u32(v[i + 2], v[i + 3]), d = vtrn2q_u32(v[i + 2], v[i + 3]);
            sorted[i / 4]                = __builtin_shufflevector(a, c, 0, 1, 4, 5);
            sorted[rows / 4 + i / 4]     = __builtin_shufflevector(b, d, 0, 1, 4, 5);
            sorted[rows / 2 + i / 4]     = __builtin_shufflevector(a, c, 2, 3, 6, 7);
            sorted[rows * 3 / 4 + i / 4] = __builtin_shufflevector(b, d, 2, 3, 6, 7);
        }
        join<rows / 2>(sorted);
        join<rows / 2>(sorted + rows / 2);
        join<rows>(sorted);
        std::memcpy(moves.data(), sorted, moves.size_bytes());
    }
}
