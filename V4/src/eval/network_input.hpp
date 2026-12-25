#pragma once

#include "position/board.hpp"
#include <algorithm>
#include <array>

namespace Neural::Input {
constexpr int width = 64;
constexpr int hidden_bias = 389 * width;
constexpr float centipawns = 100.f / 0.9f;
using Hidden = std::array<float, width>;

template<const auto& weights>
Hidden accumulate(const Board& board, const Context& ctx, bool white) {
    // Translate V4's a8-first piece codes into signed a1-first input rows once.
    // Preserve the order of additions when accumulating a position.
    alignas(64) static constexpr auto rows = [] {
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
    return h;
}
} // namespace Neural::Input
