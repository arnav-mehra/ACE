#pragma once

#include "position/board.hpp"

#include <type_traits>

namespace SEE {
// Local material values in pawn, knight, bishop, rook, queen, king order.
// A king recapture ends the exchange, so the king needs no material value.
inline constexpr int value[] = {100, 320, 330, 500, 900, 0};

template<class Side>
using Other = std::conditional_t<std::is_same_v<Side, White>, Black, White>;

template<class Side>
U64 attackers(Board& board, Square sq, U64 occ) {
    const U64 queens = board.get_bitboard(Side::QUEEN);
    const U64 bishops = board.get_bitboard(Side::BISHOP) | queens;
    const U64 rooks = board.get_bitboard(Side::ROOK) | queens;
    return occ & ((Other<Side>::PAWN_ATTACKS[sq] & board.get_bitboard(Side::PAWN))
                | (MAPPED_MOVES::KNIGHT_MOVES[sq] & board.get_bitboard(Side::KNIGHT))
                | (MAPPED_MOVES::KING_MOVES[sq] & board.get_bitboard(Side::KING))
                | (KMAGICS::get_b_attacks(sq, occ) & bishops)
                | (KMAGICS::get_r_attacks(sq, occ) & rooks));
}

// Only the target changes hands. Removing each source from occupancy reveals
// x-rays. The original piece on the target must never count as an attacker.
template<class Side>
bool recapture_at_least(Board& board, Square target, U64 occ, int victim, int required) {
    if (required <= 0) return true; // Declining the exchange gains zero.
    const bool promotion_rank = target < 8 || target >= 56;
    if (required > victim && !promotion_rank) return false;

    const U64 candidates = attackers<Side>(board, target, occ);
    if (!candidates) return false;
    for (int pc = Side::PAWN; pc <= Side::KING; ++pc) {
        U64 sources = candidates & board.get_bitboard(pc);
        while (sources) {
            const U64 next = occ & ~(1ULL << pop_lsb(sources));
            const Square king = pc == Side::KING ? target : lsb(board.get_bitboard(Side::KING));
            if (attackers<Other<Side>>(board, king, next) & ~(1ULL << target)) continue;
            if (pc == Side::KING) return victim >= required;

            // Take the least valuable legal attacker. Either side can stop.
            const bool promotes = pc == Side::PAWN && promotion_rank;
            const int cost = value[pc - Side::PAWN];
            const int bonus = promotes ? value[4] - cost : 0;
            // The opponent must gain one more than our surplus to refute the capture.
            const int reply_needed = victim + bonus - required + 1;
            return !recapture_at_least<Other<Side>>(board, target, next, cost + bonus, reply_needed);
        }
    }
    return false;
}

// For a regular capture the target stays occupied. Ordering can supply the
// post-capture occupancy by clearing the source without modifying the board.
template<class Mover>
bool loses_material(Board& board, Move move, Piece attacker, U64 after) {
    if (move.get_flag() != Flag::REGULAR || move.get_capture() == Piece::NA) return false;
    const int captured = value[int(move.get_capture()) % 6];
    const int moved = value[int(attacker) % 6];
    return moved > captured &&
           recapture_at_least<Other<Mover>>(board, move.get_to(), after, moved, captured + 1);
}

// Ordinary captures leave the target occupied. Look for direct and
// discovered checks after vacating the source and moving to the target.
template<class Mover>
bool prune_before(Board& board, Move move) {
    const auto pc = board.get_board(move.get_from());
    const U64 after = board.get_occ() & ~move.get_from_bit();
    if (!loses_material<Mover>(board, move, pc, after)) return false;

    const Square king = lsb(board.get_bitboard(Mover::OPP_KING));
    const U64 to = move.get_to_bit();
    const U64 queens = board.get_bitboard(Mover::QUEEN) | (pc == Piece(Mover::QUEEN) ? to : 0);
    const U64 rooks = board.get_bitboard(Mover::ROOK) | (pc == Piece(Mover::ROOK) ? to : 0);
    const U64 bishops = board.get_bitboard(Mover::BISHOP) | (pc == Piece(Mover::BISHOP) ? to : 0);
    // Only a knight or slider can lose material on a regular capture.
    return !(after & ((KMAGICS::get_r_attacks(king, after) & (rooks | queens))
                    | (KMAGICS::get_b_attacks(king, after) & (bishops | queens))))
        && !(pc == Piece(Mover::KNIGHT) && (MAPPED_MOVES::get_n_attacks(king) & to));
}

// Called after making a legal tactical move outside check. A check can force
// play away from the target, so keep it even if the local exchange loses.
template<class Mover>
bool prune(Board& board, Move move) {
    return loses_material<Mover>(board, move, board.get_board(move.get_to()), board.get_occ())
        && !board.get_checks<Other<Mover>>();
}
}
