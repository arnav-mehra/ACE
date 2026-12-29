#pragma once

#include "core/types.hpp"
#include <arm_neon.h>
#include <array>

namespace Neural::Q16 {
// Lay out the four weight vectors consumed by one block of eight inputs together.
template<std::size_t Size>
consteval auto block_weights(const std::array<I16, Size>& weights) {
    static_assert(Size % 32 == 0);
    std::array<I16, Size> blocked{};
    for (std::size_t i = 0; i < Size / 4; i += 8)
        for (int j = 0; j < 4; ++j)
            for (int k = 0; k < 8; ++k)
                blocked[i * 4 + j * 8 + k] = weights[j * (Size / 4) + i + k];
    return blocked;
}

template<std::size_t N>
inline I64 neon_output(const std::array<I16, N>& h, const std::array<I16, N>& scale,
                       const std::array<I16, 4 * N>& blocked, const std::array<I32, 4>& offset,
                       const std::array<I32, 4>& factor) {
    static_assert(N % 8 == 0);
    // Separate the low and high multiply-add chains until the final reduction.
    int32x4_t low[4]{}, high[4]{};
#ifdef __clang__
    #pragma clang loop unroll_count(4)
#endif
    for (std::size_t i = 0; i < N; i += 8) {
        const auto v = vld1q_s16(h.data() + i);
        const auto s = vld1q_s16(scale.data() + i);
        const auto lo = vmull_s16(vget_low_s16(v), vget_low_s16(s));
        const auto hi = vmull_high_s16(v, s);
        const auto a = vcombine_s16(vqrshrn_n_s32(lo, 8), vqrshrn_n_s32(hi, 8));
        const auto clipped = vmaxq_s16(a, vdupq_n_s16(0));
        const auto x = vrshrq_n_s16(vqrdmulhq_s16(clipped, clipped), 1);
        for (int j = 0; j < 4; ++j) {
            const auto w = vld1q_s16(blocked.data() + i * 4 + j * 8);
            low[j] = vmlal_s16(low[j], vget_low_s16(x), vget_low_s16(w));
            high[j] = vmlal_high_s16(high[j], x, w);
        }
    }
    for (int j = 0; j < 4; ++j) low[j] = vaddq_s32(low[j], high[j]);
    const auto a = vpaddq_s32(low[0], low[1]);
    const auto b = vpaddq_s32(low[2], low[3]);
    const auto v = vaddq_s32(vpaddq_s32(a, b), vld1q_s32(offset.data()));

    // Match the rounded negative slope in finish(). The exporter bounds n below
    // 2^31, where floor(n / 100) equals (n * ceil(2^37 / 100)) >> 37.
    const auto zero = vdupq_n_s32(0);
    // Saturate the magnitude of INT32_MIN without changing the quotient.
    const auto n = vqaddq_s32(vmaxq_s32(vnegq_s32(v), zero), vdupq_n_s32(50));
    const auto quotient = vshrq_n_s32(vqdmulhq_s32(n, vdupq_n_s32(1374389535)), 6);
    const auto act = vsubq_s32(vmaxq_s32(v, zero), quotient);
    const auto w = vld1q_s32(factor.data());
    const auto product = vmull_s32(vget_low_s32(act), vget_low_s32(w));
    return vaddvq_s64(vmlal_high_s32(product, act, w));
}
} // namespace Neural::Q16
