#pragma once

#include "input.hpp"
#include "search/score.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <type_traits>

// Emscripten maps the same NEON intrinsics to portable 128-bit WASM SIMD.
#if (defined(__aarch64__) && defined(__ARM_NEON)) || (defined(__EMSCRIPTEN__) && defined(__wasm_simd128__))
#define MYCHESS_VECTOR_OUTPUT
#include <arm_neon.h>
#endif

namespace Neural::Input {
// Both 64 → 4 → 1 networks export the second matrix one row per output.
template<const auto& weights, int inputs>
struct Output {
    static constexpr int second = (inputs + 1) * width;
    static constexpr int extra = 4;
    static constexpr int second_bias = second + extra * width;
    static constexpr int output = second_bias + extra;
    static constexpr int intercept = output + extra;
    static_assert(std::size(weights) == intercept + 1);

    // Bound the output by summing the absolute contribution from each
    // first-layer activation. Leaky ReLU has slope at most one.
    static constexpr auto contributions = [] {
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
    // Bound both signs separately. Each squared clipped activation is in
    // [0, 1], and the second layer's leaky ReLU is monotone.
    static_assert([] {
        double low = weights[intercept], high = low;
        auto activate = [](double v) { return v > 0 ? v : v * 0.01f; };
        for (int j = 0; j < extra; ++j) {
            double lo = weights[second_bias + j], hi = lo;
            for (int i = 0; i < width; ++i) {
                const double w = weights[second + j * width + i];
                lo += std::min(0.0, w);
                hi += std::max(0.0, w);
            }
            const double a = weights[output + j] * activate(lo);
            const double b = weights[output + j] * activate(hi);
            low += std::min(a, b);
            high += std::max(a, b);
        }
        // Allow for floating-point roundoff using the absolute term sum,
        // then leave one additional centipawn for integer rounding.
        double total = 0;
        for (double term : contributions) total += term;
        const double slack = total * 128 * std::numeric_limits<float>::epsilon();
        return (std::max(-low, high) + slack) * centipawns < Mate::threshold - 1;
    }());

    using Layer = std::array<float, extra>;

    static float output_score(const Layer& values) {
        float score = weights[intercept];
        for (int j = 0; j < extra; ++j) {
            const float value = values[j];
            score += weights[output + j] * (value > 0 ? value : 0.01f * value);
        }
        return score * centipawns;
    }

#ifdef MYCHESS_VECTOR_OUTPUT
    // Each NEON load supplies one input's weights for all four outputs.
    static_assert(extra == 4 && width % 8 == 0);
    alignas(64) static constexpr auto transposed = [] {
        std::array<float, width * extra> rows{};
        for (int i = 0; i < width; ++i)
            for (int j = 0; j < extra; ++j)
                rows[i * extra + j] = weights[second + j * width + i];
        return rows;
    }();

    // Allow for both reduction orders. Each term passes through at most
    // 65 roundings in the scalar dot or 13 in the vector dot (including
    // a separate multiply on WASM), plus 7 in each output calculation.
    // Use 104 half-epsilons with slack for
    // rounding the bound itself. Scale by actual activations for a tighter
    // bound than assuming all 64 units are fully active.
    static constexpr auto error = [] {
        std::array<float, width + 1> margin{};
        for (int i = 0; i <= width; ++i)
            margin[i] = contributions[i] * centipawns * 52 * std::numeric_limits<float>::epsilon();
        return margin;
    }();
#endif

    // Keep the uncommon sequential reduction out of the SIMD path so that
    // its temporaries do not force spills on every evaluation.
    [[gnu::noinline]] static float sequential(const Hidden& h) {
        Layer values;
        // Portable path and exact original order near half-centipawns.
        for (int j = 0; j < extra; ++j) {
            float value = weights[second_bias + j];
            for (int i = 0; i < width; ++i)
                value += weights[second + j * width + i] * h[i];
            values[j] = value;
        }
        return output_score(values);
    }

    template<class Fallback = std::nullptr_t>
    static I16 score(Hidden h, Fallback recompute = nullptr) {
#ifdef MYCHESS_VECTOR_OUTPUT
        // Eight independent sums preserve the original vector dot's FP32 reduction order.
        float32x4_t acc[8]{};
        float32x4_t margins[2]{};
#if defined(__clang__)
#pragma clang loop unroll(full)
#endif
        for (int i = 0; i < width; i += 4) {
            const auto x = vld1q_f32(h.data() + i);
            const auto clipped = vminq_f32(vmaxq_f32(x, vdupq_n_f32(0)), vdupq_n_f32(1));
            const auto active = vmulq_f32(clipped, clipped);
            // Only the sequential fallback needs a copy of the activated inputs.
            if constexpr (std::is_same_v<Fallback, std::nullptr_t>)
                vst1q_f32(h.data() + i, active);

            auto& margin = margins[(i / 4) % 2];
            margin = vfmaq_f32(margin, active, vld1q_f32(error.data() + i));
            for (int j = 0; j < 4; ++j) {
                const auto row = vld1q_f32(transposed.data() + (i + j) * extra);
                auto& sum = acc[i % 8 + j];
                sum = vfmaq_n_f32(sum, row, active[j]);
            }
        }
        for (int i = 0; i < 4; ++i) acc[i] = vaddq_f32(acc[i], acc[i + 4]);
        const auto sum = vaddq_f32(vaddq_f32(acc[0], acc[1]), vaddq_f32(acc[2], acc[3]));
        Layer values;
        vst1q_f32(values.data(), vaddq_f32(vld1q_f32(weights.data() + second_bias), sum));
        const float cp = output_score(values);
        const float margin = error[width] + vaddvq_f32(vaddq_f32(margins[0], margins[1]));
#else
        for (auto& v : h) {
            v = std::clamp(v, 0.f, 1.f);
            v *= v;
        }
        const float cp = sequential(h);
        constexpr float margin = 0;
#endif
        const float rounded = std::round(cp);
        if constexpr (!std::is_same_v<Fallback, std::nullptr_t>) {
            // Incremental FP32 sums can drift in either direction. Allow an
            // extra 0.005 cp (empirical) before rounding at a half-centipawn.
            if (std::abs(cp - rounded) >= 0.495f - margin) return recompute();
        }
#ifdef MYCHESS_VECTOR_OUTPUT
        else if (std::abs(cp - rounded) >= 0.5f - margin) {
            return static_cast<I16>(std::lround(sequential(h)));
        }
#endif
        return static_cast<I16>(rounded);
    }
};
} // namespace Neural::Input

#undef MYCHESS_VECTOR_OUTPUT
