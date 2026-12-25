#include "network.hpp"
#include "search/score.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace {
constexpr int width = 64;
constexpr int inputs = 389;
constexpr int hidden_bias = inputs * width;
constexpr int output = hidden_bias + width;
constexpr int intercept = output + width;

// V2 run 037, input-major hidden weights, hidden biases, output weights and bias.
constexpr std::uint32_t bits[] = {
#include "huber100.inc"
};
static_assert(std::size(bits) == intercept + 1);
constexpr auto weights = std::bit_cast<std::array<float, std::size(bits)>>(bits);
constexpr float centipawns = 100.f / 0.9f;

// Each hidden activation is in [0, 1]. Even the sum of absolute output
// weights and bias must stay clear of the reserved mate scores.
constexpr double output_bound = [] {
    double bound = 0;
    for (int i = output; i <= intercept; ++i)
        bound += weights[i] < 0 ? -weights[i] : weights[i];
    return bound * centipawns;
}();
static_assert(output_bound < Mate::threshold - 1);

// Translate V4's a8-first piece codes into signed a1-first input rows once.
// Preserve the order of additions when accumulating a position.
using Hidden = std::array<float, width>;
alignas(64) constexpr auto rows = [] {
    std::array<Hidden, 12 * 64> table{};
    for (int pc = 0; pc < 12; ++pc) {
        for (int sq = 0; sq < 64; ++sq) {
            const int input = 64 * (pc % 6) + (sq ^ 56);
            for (int i = 0; i < width; ++i)
                table[64 * pc + sq][i] = (pc < 6 ? 1.f : -1.f) * weights[input * width + i];
        }
    }
    return table;
}();

#if defined(__aarch64__) && defined(__ARM_NEON)
float parallel_score(const Hidden& h) {
    static_assert(width % 16 == 0);
    const auto zero = vdupq_n_f32(0.f);
    const auto one = vdupq_n_f32(1.f);
    auto term = [&](int i) {
        const auto v = vminq_f32(vmaxq_f32(vld1q_f32(h.data() + i), zero), one);
        return vmulq_f32(vmulq_f32(vld1q_f32(weights.data() + output + i), v), v);
    };
    auto a = zero, b = zero, c = zero, d = zero;
    for (int i = 0; i < width; i += 16) {
        a = vaddq_f32(a, term(i));
        b = vaddq_f32(b, term(i + 4));
        c = vaddq_f32(c, term(i + 8));
        d = vaddq_f32(d, term(i + 12));
    }
    const auto sum = vaddq_f32(vaddq_f32(a, b), vaddq_f32(c, d));
    return (weights[intercept] + vaddvq_f32(sum)) * centipawns;
}
#endif
}

I16 Neural::evaluate(const Board& board, const Context& ctx, bool white) {
    Hidden h;
    std::copy_n(weights.data() + hidden_bias, width, h.begin());
    auto add = [&](const float* row) {
        for (int i = 0; i < width; ++i) h[i] += row[i];
    };
    for (U64 occ = board.get_occ(); occ;) {
        const int sq = pop_lsb(occ);
        const int pc = int(board.get_board(sq));
        add(rows[64 * pc + sq].data());
    }
    for (int i = 0; i < 4; ++i)
        if (ctx.rights & (1 << i)) add(weights.data() + (384 + i) * width);
    if (white) add(weights.data() + 388 * width);

#if defined(__aarch64__) && defined(__ARM_NEON)
    // Reordering float sums can affect rounding near half-centipawns. Bound
    // both reductions by allowing one epsilon per hidden unit times the
    // absolute output bound. Fall through to the original order if uncertain.
    constexpr float margin = width * std::numeric_limits<float>::epsilon() * output_bound;
    const float cp = parallel_score(h);
    const float rounded = std::round(cp);
    if (std::abs(cp - rounded) < 0.5f - margin) return static_cast<I16>(rounded);
#endif

    float score = weights[intercept];
    for (int i = 0; i < width; ++i) {
        const float v = std::clamp(h[i], 0.f, 1.f);
        score += weights[output + i] * v * v;
    }
    return static_cast<I16>(std::lround(score * centipawns));
}

I16 Neural::Cache::evaluate(const Board& board, const Context& ctx, bool white) {
    constexpr std::size_t count = 8192;
    if (entries.empty()) entries.resize(count);
    auto& entry = entries[ctx.hash % count];

    // The hash selects a slot only. Check every input before reusing a score.
    std::array<U8, 64> pieces;
    for (int i = 0; i < 64; ++i) pieces[i] = static_cast<U8>(board.get_board(i));
    if (entry.rights == ctx.rights && entry.white == white && entry.pieces == pieces)
        return entry.score;

    const I16 score = Neural::evaluate(board, ctx, white);
    entry = {pieces, score, ctx.rights, white};
    return score;
}
