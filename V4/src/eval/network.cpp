#include "network.hpp"
#include "search/score.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace {
constexpr int width = 64;
constexpr int inputs = 389;
constexpr int hidden_bias = inputs * width;
constexpr int output = hidden_bias + width;
constexpr int intercept = output + width;

// V2 run 030, input-major hidden weights, hidden biases, output weights and bias.
constexpr std::uint32_t bits[] = {
#include "huber100.inc"
};
static_assert(std::size(bits) == intercept + 1);
constexpr auto weights = std::bit_cast<std::array<float, std::size(bits)>>(bits);
constexpr float centipawns = 100.f / 0.9f;

// Each hidden activation is in [0, 1]. Even the sum of absolute output
// weights and bias must stay clear of the reserved mate scores.
static_assert([] {
    double bound = 0;
    for (int i = output; i <= intercept; ++i)
        bound += weights[i] < 0 ? -weights[i] : weights[i];
    return bound * centipawns < Mate::threshold - 1;
}());
}

I16 Neural::evaluate(const Board& board, const Context& ctx, bool white) {
    std::array<float, width> h;
    std::copy_n(weights.data() + hidden_bias, width, h.begin());
    auto add = [&](int input, float sign) {
        for (int i = 0; i < width; ++i) h[i] += sign * weights[input * width + i];
    };

    // V4 starts at a8. The six signed network planes start at a1 for both colors.
    for (U64 occ = board.get_occ(); occ;) {
        const int sq = pop_lsb(occ);
        const int pc = int(board.get_board(sq));
        add(64 * (pc % 6) + (sq ^ 56), pc < 6 ? 1.f : -1.f);
    }
    for (int i = 0; i < 4; ++i)
        if (ctx.rights & (1 << i)) add(384 + i, 1.f);
    if (white) add(388, 1.f);

    float score = weights[intercept];
    for (int i = 0; i < width; ++i) {
        const float v = std::clamp(h[i], 0.f, 1.f);
        score += weights[output + i] * v * v;
    }
    return static_cast<I16>(std::lround(score * centipawns));
}
