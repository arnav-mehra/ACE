#include "eval/network.hpp"

I16 Neural::Cache::evaluate(const Board& board, const Context& ctx, bool white) {
    constexpr std::size_t count = 8192;
    if (entries.empty()) entries.resize(count);
    auto& entry = entries[ctx.hash % count];

    // Reject mismatches using ten high hash bits, the turn and four castling bits.
    // A matching tag still requires an exact piece comparison.
    const U16 tag = ((ctx.hash >> 54) << 5) | (U16(white) << 4) | ctx.rights;
    Pieces pieces;
    for (int i = 0; i < 64; ++i) pieces[i] = static_cast<U8>(board.get_board(i));
    // Two 4-bit pieces per byte. Keep an exact comparison on tag matches.
    Packed packed;
    for (int i = 0; i < 32; ++i)
        packed[i] = pieces[i] | (pieces[i+32] << 4);
    if (entry.tag == tag && entry.pieces == packed)
        return entry.score;

    const bool mover_relative = predict == Neural::evaluate_q16_128 || predict == Neural::evaluate_q16 ||
                                predict == Neural::evaluate447 || predict == Neural::evaluate208;
    const I16 score = mover_relative ? evaluate_mover(board, ctx, white, pieces)
                                     : uncached(board, ctx, white);
    entry = {packed, score, tag};
    return score;
}
