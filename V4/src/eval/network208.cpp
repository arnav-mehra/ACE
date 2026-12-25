#include "network.hpp"
#include "network_output.hpp"

#include <bit>

namespace {
using namespace Neural::Input;
constexpr std::uint32_t bits[] = {
#include "epoch208.inc"
};
alignas(64) constexpr auto weights = std::bit_cast<std::array<float, std::size(bits)>>(bits);

constexpr U64 flip_ranks(U64 x) {
    // Reverse the eight rank bytes (C++20 has no std::byteswap).
    x = ((x & 0x00ff00ff00ff00ffULL) << 8) | ((x >> 8) & 0x00ff00ff00ff00ffULL);
    x = ((x & 0x0000ffff0000ffffULL) << 16) | ((x >> 16) & 0x0000ffff0000ffffULL);
    return (x << 32) | (x >> 32);
}

// With Black to move, reflect ranks and swap the two sets of piece planes.
// Accumulate in canonical order so color reversals round identically.
template<bool white>
Hidden accumulate_mover(const Board& board, const Context& ctx) {
    Hidden h;
    std::copy_n(weights.data() + 772 * width, width, h.begin());
    auto add = [&](int input) {
        const auto* row = weights.data() + input * width;
        for (int i = 0; i < width; ++i) h[i] += row[i];
    };
    U64 occ = board.get_occ();
    if constexpr (!white) occ = flip_ranks(occ);
    while (occ) {
        const int sq = pop_lsb(occ);
        const int pc = int(board.get_board(white ? sq : (sq ^ 56)));
        const int plane = white ? pc : (pc < 6 ? pc + 6 : pc - 6);
        add(64 * plane + (sq ^ 56));
    }
    // Map KQkq to the mover first, then add only the active rows.
    unsigned rights = ctx.rights;
    if constexpr (!white) rights = ((rights & 3) << 2) | (rights >> 2);
    while (rights) {
        add(768 + std::countr_zero(rights));
        rights &= rights - 1;
    }
    return h;
}
}

I16 Neural::evaluate208(const Board& board, const Context& ctx, bool white) {
    // The network predicts for the mover. V4 static scores are White-relative.
    using Head = Output<weights, 772>;
    if (white) return Head::score(accumulate_mover<true>(board, ctx));
    return -Head::score(accumulate_mover<false>(board, ctx));
}
