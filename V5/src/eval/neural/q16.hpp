#pragma once

#include "input.hpp"
#include <bit>
#if defined(__aarch64__) && defined(__ARM_NEON)
#include "q16_neon.hpp"
#endif

namespace Neural::Q16 {
template<const auto& bytes>
struct Network {
    static constexpr int width = bytes[5];
    static_assert(width == 64 || width == 128);
    using Hidden = std::array<I16, width>;

    static_assert(bytes[0] == 'A' && bytes[1] == 'C' && bytes[2] == 'E' && bytes[3] == 'Q');
    static_assert(bytes[4] == 1 && bytes[6] == 16 && bytes[7] == 16);
    static constexpr int shift = bytes[8];
    static_assert(shift > 0 && shift < 63);

    template<typename T, std::size_t N>
    static consteval auto read(std::size_t pos) {
        std::array<T, N> result{};
        if constexpr (sizeof(T) == 2) {
            // Keep the large feature table within Clang's constexpr step limit.
            auto* dst = result.data();
            const auto* src = bytes + pos;
            for (std::size_t i = 0; i < N; ++i)
                dst[i] = I16(src[2*i] | (U16(src[2*i + 1]) << 8));
            return result;
        }
        for (auto& value : result) {
            U64 bits = 0;
            for (unsigned i = 0; i < sizeof(T); ++i)
                bits |= U64(bytes[pos++]) << (8 * i);
            value = static_cast<T>(bits);
        }
        return result;
    }

    // The first 772 rows encode pieces and rights. The final row is the bias.
    alignas(64) static constexpr auto first = read<I16, 773 * width>(9);
    alignas(64) static constexpr auto normalize = read<I16, width>(9 + sizeof(first));
    alignas(64) static constexpr auto second = read<I16, 4 * width>(9 + sizeof(first) + sizeof(normalize));
    static constexpr auto offsets_at = 9 + sizeof(first) + sizeof(normalize) + sizeof(second);
    static constexpr auto offset = read<I32, 4>(offsets_at);
    static constexpr auto factor = read<I32, 4>(offsets_at + sizeof(offset));
    static constexpr I64 intercept = read<I64, 1>(offsets_at + sizeof(offset) + sizeof(factor))[0];
    static_assert(sizeof(bytes) == offsets_at + sizeof(offset) + sizeof(factor) + sizeof(intercept));

    static inline I16 round_score(I64 result) {
        // The fitted factors include the centipawn conversion. Round ties away from zero.
        return I16((result + (I64(1) << (shift - 1)) - (result < 0)) >> shift);
    }

    static inline I16 finish(const std::array<I32, 4>& dots) {
        I64 result = intercept;
        for (int j = 0; j < 4; ++j) {
            const I32 v = dots[j] + offset[j];
            // Leaky ReLU with slope 0.01, rounded to nearest.
            const I32 activated = v >= 0 ? v : (v - 50) / 100;
            result += I64(activated) * factor[j];
        }
        return round_score(result);
    }

    // Portable reference with the same rounding at each step as the NEON kernel.
    static inline I16 scalar(const Hidden& h) {
        std::array<I32, 4> dots{};
        for (int i = 0; i < width; ++i) {
            const int a = std::clamp((h[i] * normalize[i] + 128) >> 8, 0, 32767);
            const int squared = (a * a + 16384) >> 15;
            const int x = (squared + 1) >> 1;
            for (int j = 0; j < 4; ++j) dots[j] += x * second[j * width + i];
        }
        return finish(dots);
    }

    static inline I16 score(const Hidden& h) {
#if defined(__aarch64__) && defined(__ARM_NEON)
        // The smaller network runs faster with a fully unrolled loop.
        if constexpr (width == 128) {
            alignas(64) static constexpr auto blocked = block_weights(second);
            return round_score(intercept + neon_output(h, normalize, blocked, offset, factor));
        }
        static_assert(width % 8 == 0);
        int32x4_t sums[4]{};
#ifdef __clang__
        #pragma clang loop unroll(full)
#endif
        for (int i = 0; i < width; i += 8) {
            const auto v = vld1q_s16(h.data() + i);
            const auto scale = vld1q_s16(normalize.data() + i);
            const auto lo = vmull_s16(vget_low_s16(v), vget_low_s16(scale));
            const auto hi = vmull_high_s16(v, scale);
            const auto a = vcombine_s16(vqrshrn_n_s32(lo, 8), vqrshrn_n_s32(hi, 8));
            const auto clipped = vmaxq_s16(a, vdupq_n_s16(0));
            const auto x = vrshrq_n_s16(vqrdmulhq_s16(clipped, clipped), 1);
            for (int j = 0; j < 4; ++j) {
                const auto w = vld1q_s16(second.data() + j * width + i);
                sums[j] = vmlal_s16(sums[j], vget_low_s16(x), vget_low_s16(w));
                sums[j] = vmlal_high_s16(sums[j], x, w);
            }
        }
        return finish({vaddvq_s32(sums[0]), vaddvq_s32(sums[1]),
                       vaddvq_s32(sums[2]), vaddvq_s32(sums[3])});
#else
        return scalar(h);
#endif
    }
};
} // namespace Neural::Q16
