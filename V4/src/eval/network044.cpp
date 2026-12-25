#include "network.hpp"
#include "network_input.hpp"
#include "search/score.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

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

// The first layer is bounded by one. Leaky ReLU never increases
// magnitude, so propagate absolute weight sums through both layers.
constexpr double output_bound = [] {
    auto magnitude = [](double v) { return v < 0 ? -v : v; };
    double bound = magnitude(weights[intercept]);
    for (int j = 0; j < extra; ++j) {
        double limit = magnitude(weights[second_bias + j]);
        for (int i = 0; i < width; ++i)
            limit += magnitude(weights[second + j * width + i]);
        bound += magnitude(weights[output + j]) * limit;
    }
    return bound * centipawns;
}();
static_assert(output_bound < Mate::threshold - 1);
}

I16 Neural::evaluate044(const Board& board, const Context& ctx, bool white) {
    Hidden h = Input::accumulate<weights>(board, ctx, white);
    for (auto& v : h) {
        v = std::clamp(v, 0.f, 1.f);
        v *= v;
    }
    float score = weights[intercept];
    for (int j = 0; j < extra; ++j) {
        float value = weights[second_bias + j];
        for (int i = 0; i < width; ++i)
            value += weights[second + j * width + i] * h[i];
        score += weights[output + j] * (value > 0 ? value : 0.01f * value);
    }
    return static_cast<I16>(std::lround(score * centipawns));
}
