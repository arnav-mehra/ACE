#include "network.hpp"
#include "network_input.hpp"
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
using namespace Neural::Input;
constexpr int second = hidden_bias + width;
constexpr int extra = 4;
constexpr int second_bias = second + extra * width;
constexpr int output = second_bias + extra;
constexpr int intercept = output + extra;

// V2 run 044. The second weight matrix is stored one row per output.
constexpr std::uint32_t bits[] = {
#include "run044.inc"
};
static_assert(std::size(bits) == intercept + 1);
constexpr auto weights = std::bit_cast<std::array<float, std::size(bits)>>(bits);

// Bound the output by summing the absolute contribution from each
// first-layer activation. Leaky ReLU has slope at most one.
constexpr auto contributions = [] {
    auto magnitude = [](double v) { return v < 0 ? -v : v; };
    std::array<double, width + 1> terms{};
    terms[width] = magnitude(weights[intercept]);
    for (int j = 0; j < extra; ++j) {
        const double factor = magnitude(weights[output + j]);
        terms[width] += factor * magnitude(weights[second_bias + j]);
        for (int i = 0; i < width; ++i)
            terms[i] += factor * magnitude(weights[second + j * width + i]);
    }
    return terms;
}();
static_assert([] {
    double bound = 0;
    for (double term : contributions) bound += term;
    return bound * centipawns < Mate::threshold - 1;
}());

using Layer = std::array<float, extra>;

float output_score(const Layer& values) {
    float score = weights[intercept];
    for (int j = 0; j < extra; ++j) {
        const float value = values[j];
        score += weights[output + j] * (value > 0 ? value : 0.01f * value);
    }
    return score * centipawns;
}

#if defined(__aarch64__) && defined(__ARM_NEON)
float dot(const Hidden& h, const float* w) {
    static_assert(width % 8 == 0);
    float32x4_t a{}, b{};
    for (int i = 0; i < width; i += 8) {
        a = vfmaq_f32(a, vld1q_f32(h.data() + i), vld1q_f32(w + i));
        b = vfmaq_f32(b, vld1q_f32(h.data() + i + 4), vld1q_f32(w + i + 4));
    }
    return vaddvq_f32(vaddq_f32(a, b));
}

// Allow for both reduction orders. Each term passes through at most
// 65 roundings in the scalar dot or 12 in the vector dot, plus at most
// 7 in each output calculation. Use 104 half-epsilons with slack for
// rounding the bound itself. Scale by actual activations for a tighter
// bound than assuming all 64 units are fully active.
constexpr auto error = [] {
    std::array<float, width + 1> margin{};
    for (int i = 0; i <= width; ++i)
        margin[i] = contributions[i] * centipawns * 52 * std::numeric_limits<float>::epsilon();
    return margin;
}();
#endif
}

I16 Neural::evaluate044(const Board& board, const Context& ctx, bool white) {
    Hidden h = Input::accumulate<weights>(board, ctx, white);
    for (auto& v : h) {
        v = std::clamp(v, 0.f, 1.f);
        v *= v;
    }
    Layer values;
#if defined(__aarch64__) && defined(__ARM_NEON)
    for (int j = 0; j < extra; ++j)
        values[j] = weights[second_bias + j] + dot(h, weights.data() + second + j * width);
    const float cp = output_score(values);
    const float rounded = std::round(cp);
    const float margin = error[width] + dot(h, error.data());
    if (std::abs(cp - rounded) < 0.5f - margin) return static_cast<I16>(rounded);
#endif

    // Portable path and exact original order near half-centipawns.
    for (int j = 0; j < extra; ++j) {
        float value = weights[second_bias + j];
        for (int i = 0; i < width; ++i)
            value += weights[second + j * width + i] * h[i];
        values[j] = value;
    }
    return static_cast<I16>(std::lround(output_score(values)));
}
