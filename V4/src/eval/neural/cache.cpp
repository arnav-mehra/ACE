#include "eval/network.hpp"

I16 Neural::Cache::evaluate(const Board& board, const Context& ctx, bool white) {
    constexpr std::size_t count = 8192;
    if (entries.empty()) entries.resize(count);
    auto& entry = entries[ctx.hash % count];

    // The hash selects a slot only. Check every input before reusing a score.
    Pieces pieces;
    for (int i = 0; i < 64; ++i) pieces[i] = static_cast<U8>(board.get_board(i));
    if (entry.rights == ctx.rights && entry.white == white && entry.pieces == pieces)
        return entry.score;

    const I16 score = predict != Neural::evaluate208 ? uncached(board, ctx, white)
                    : white ? incremental208<true>(board, ctx, pieces)
                            : incremental208<false>(board, ctx, pieces);
    entry = {pieces, score, ctx.rights, white};
    return score;
}
