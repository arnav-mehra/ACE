#include "eval/network.hpp"
#include "output.hpp"
#include "q16.hpp"

#include <bit>
#include <type_traits>
#ifdef __wasm_simd128__
#include <wasm_simd128.h>
#endif

namespace {
using namespace Neural::Input;
constexpr std::uint32_t bits208[] = {
#include "epoch208.inc"
};
constexpr std::uint32_t bits447[] = {
#include "epoch447.inc"
};
alignas(64) constexpr auto e208 = std::bit_cast<std::array<float, std::size(bits208)>>(bits208);
alignas(64) constexpr auto e447 = std::bit_cast<std::array<float, std::size(bits447)>>(bits447);

constexpr U64 flip_ranks(U64 x) {
    // Reverse the eight rank bytes (C++20 has no std::byteswap).
    x = ((x & 0x00ff00ff00ff00ffULL) << 8) | ((x >> 8) & 0x00ff00ff00ff00ffULL);
    x = ((x & 0x0000ffff0000ffffULL) << 16) | ((x >> 16) & 0x0000ffff0000ffffULL);
    return (x << 32) | (x >> 32);
}

template<bool white, const auto& weights>
const auto* piece_row(int sq, int pc) {
    const int plane = white ? pc : (pc < 6 ? pc + 6 : pc - 6);
    return weights.data() + (64 * plane + (white ? (sq ^ 56) : sq)) * width;
}

template<typename T>
void add_row(std::array<T, width>& h, const T* row) {
    for (int i = 0; i < width; ++i) h[i] += row[i];
}

// Rebuild in canonical order so color reversals round identically.
template<bool white, const auto& weights>
auto piece_sum(const Board& board) {
    using Value = typename std::remove_cvref_t<decltype(weights)>::value_type;
    std::array<Value, width> h;
    std::copy_n(weights.data() + 772 * width, width, h.begin());
    U64 occ = board.get_occ();
    if constexpr (!white) occ = flip_ranks(occ);
    while (occ) {
        const int sq = pop_lsb(occ) ^ (white ? 0 : 56);
        add_row(h, piece_row<white, weights>(sq, int(board.get_board(sq))));
    }
    return h;
}

// Castling rights can change even when the piece placement is identical.
// Apply them to a copy, never to the saved sum.
template<bool white, const auto& weights, typename T>
T with_rights(T h, unsigned rights) {
    if constexpr (!white) rights = ((rights & 3) << 2) | (rights >> 2);
    while (rights) {
        add_row(h, weights.data() + (768 + std::countr_zero(rights)) * width);
        rights &= rights - 1;
    }
    return h;
}

U64 changed_squares(const U8* current, const U8* previous) {
#ifdef __wasm_simd128__
    U64 changed = 0;
    for (int i = 0; i < 64; i += 16) {
        const auto diff = wasm_i8x16_ne(wasm_v128_load(current + i), wasm_v128_load(previous + i));
        changed |= U64(wasm_i8x16_bitmask(diff)) << i;
    }
    return changed;
#elif defined(__aarch64__) && defined(__ARM_NEON) && !defined(__AARCH64EB__)
    // Pack byte mismatches into one bit per square by summing disjoint bits.
    const uint8x16_t bits = {1,2,4,8,16,32,64,128,1,2,4,8,16,32,64,128};
    auto mark = [&](int i) {
        return vbicq_u8(bits, vceqq_u8(vld1q_u8(current + i), vld1q_u8(previous + i)));
    };
    const auto pairs = vpaddq_u8(vpaddq_u8(mark(0), mark(16)), vpaddq_u8(mark(32), mark(48)));
    return vgetq_lane_u64(vreinterpretq_u64_u8(vpaddq_u8(pairs, pairs)), 0);
#else
    U64 changed = 0;
    for (int i = 0; i < 64; ++i) changed |= U64(current[i] != previous[i]) << i;
    return changed;
#endif
}

template<bool white, const auto& weights>
I16 full_score(const Board& board, const Context& ctx) {
    const auto sum = piece_sum<white, weights>(board);
    return Output<weights, 772>::score(with_rights<white, weights>(sum, ctx.rights));
}
}

// Networks predict for the mover. Static scores are White-relative.
I16 Neural::evaluate_q16(const Board& board, const Context& ctx, bool white) {
    using Q16::first;
    if (white) return Q16::score(with_rights<true, first>(piece_sum<true, first>(board), ctx.rights));
    return -Q16::score(with_rights<false, first>(piece_sum<false, first>(board), ctx.rights));
}

I16 Neural::evaluate447(const Board& board, const Context& ctx, bool white) {
    return white ? full_score<true, e447>(board, ctx) : -full_score<false, e447>(board, ctx);
}

I16 Neural::evaluate208(const Board& board, const Context& ctx, bool white) {
    return white ? full_score<true, e208>(board, ctx) : -full_score<false, e208>(board, ctx);
}

template<bool white, const auto& weights>
I16 Neural::Cache::incremental(const Board& board, const Context& ctx, const Pieces& pieces) {
    auto& prev = mover[white];
    U64 changed = changed_squares(pieces.data(), prev.pieces.data());
    // Limit FP32 drift to 31 updates. Rebuild directly for distant positions.
    Hidden h;
    if (!prev.remaining || pop_count(changed) > 10) {
        h = piece_sum<white, weights>(board);
        prev.remaining = 31;
    } else {
        --prev.remaining;
        h = prev.sum;
        while (changed) {
            const int sq = pop_lsb(changed);
            if (prev.pieces[sq] != U8(Piece::NA)) {
                const auto* row = piece_row<white, weights>(sq, prev.pieces[sq]);
                for (int i = 0; i < width; ++i) h[i] -= row[i];
            }
            if (pieces[sq] != U8(Piece::NA)) add_row(h, piece_row<white, weights>(sq, pieces[sq]));
        }
    }
    prev.sum = h;
    prev.pieces = pieces;
    const auto score = Output<weights, 772>::score(with_rights<white, weights>(h, ctx.rights), [&] {
        return full_score<white, weights>(board, ctx);
    });
    return white ? score : -score;
}

template<bool white>
I16 Neural::Cache::incremental_q16(const Board& board, const Context& ctx, const Pieces& pieces) {
    using Q16::first;
    auto& prev = q16[white];
    const U64 changed = changed_squares(pieces.data(), prev.pieces.data());
    Q16::Hidden h;
    if (!prev.initialized || pop_count(changed) > 10) {
        h = piece_sum<white, first>(board);
        prev.initialized = true;
    } else {
        U64 removed = changed & prev.occupied;
        U64 added = changed & board.get_occ();
        h = prev.sum;
        // Fuse one removal and addition per pass over the accumulator. A jump
        // between branches may temporarily double-occupy a square. C++20
        // narrowing wraps modulo 2^16, and the final sum fits by construction.
        while (removed && added) {
            const int from = pop_lsb(removed);
            const int to = pop_lsb(added);
            const auto* sub = piece_row<white, first>(from, prev.pieces[from]);
            const auto* add = piece_row<white, first>(to, pieces[to]);
            for (int i = 0; i < width; ++i) h[i] = I16(h[i] - sub[i] + add[i]);
        }
        while (removed) {
            const int sq = pop_lsb(removed);
            const auto* row = piece_row<white, first>(sq, prev.pieces[sq]);
            for (int i = 0; i < width; ++i) h[i] -= row[i];
        }
        while (added) {
            const int sq = pop_lsb(added);
            add_row(h, piece_row<white, first>(sq, pieces[sq]));
        }
    }
    prev.occupied = board.get_occ();
    prev.sum = h;
    prev.pieces = pieces;
    const auto score = Q16::score(with_rights<white, first>(h, ctx.rights));
    return white ? score : -score;
}

I16 Neural::Cache::evaluate_mover(const Board& board, const Context& ctx, bool white, const Pieces& pieces) {
    if (predict == Neural::evaluate_q16)
        return white ? incremental_q16<true>(board, ctx, pieces)
                     : incremental_q16<false>(board, ctx, pieces);
    if (predict == Neural::evaluate447)
        return white ? incremental<true, e447>(board, ctx, pieces)
                     : incremental<false, e447>(board, ctx, pieces);
    return white ? incremental<true, e208>(board, ctx, pieces)
                 : incremental<false, e208>(board, ctx, pieces);
}
