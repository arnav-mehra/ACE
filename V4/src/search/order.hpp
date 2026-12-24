#pragma once

#include "history.hpp"
#include "position/board.hpp"
#include <algorithm>

namespace MoveOrdering {
    constexpr U32 PC_VALS[16] = {
        7, 29, 30, 46, 90, 120,
        7, 29, 30, 46, 90, 120
    };

    constexpr U32 FLAG_VALS[7] = {
        0, 0, 0, 29, 30, 46, 90
    };

    constexpr U32 MAX_SCORE = (0b1U << 11) - 1U;

    constexpr U32 QUIET_SCORE = 255U;

    constexpr U32 CAPT_SCORE = (
        PC_VALS[(int)Piece::WHITE_KING]
        - PC_VALS[(int)Piece::WHITE_PAWN]
        + QUIET_SCORE
        + 1U
    );

    inline U32 score(KillerTable& killers, Board& board, Move& move, Move& priority, U16 depth) {
        if (move.get_masked() == priority.get_masked()) return MAX_SCORE;

        const auto piece = board.get_board(move.get_from());
        const auto captured = move.get_capture();
        const auto flag = move.get_flag();
        const bool promotion = flag >= Flag::KNIGHT_PROMO;

        if (captured != Piece::NA) {
            const auto bonus = CAPT_SCORE + PC_VALS[int(captured)] - PC_VALS[int(piece)];
            return promotion ? bonus + FLAG_VALS[int(flag)] - 100U : bonus;
        }
        if (killers.has_quiet(move, depth)) return CAPT_SCORE - 1U;
        if (promotion) return CAPT_SCORE - PC_VALS[int(Piece::WHITE_PAWN)] + FLAG_VALS[int(flag)];

        const auto history = killers.history[piece <= Piece::WHITE_KING][move.get_from()][move.get_to()];
        return std::min(history, QUIET_SCORE);
    }

    template<class Color, GenType type>
    void generate(KillerTable& killers, Board& board, MoveList& moves, Context& ctx, Move priority = {}, U16 depth = 0) {
        board.gen_moves<Color, type>(moves, ctx);
        for (int i = 0; i < moves.size(); ++i) {
            moves[i].set_score(score(killers, board, moves[i], priority, depth));
        }
        moves.sort();
    }
}
