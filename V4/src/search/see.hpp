#pragma once

#include "position/board.hpp"

#include <algorithm>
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
int recapture(Board& board, Square target, U64 occ, int victim) {
    const U64 candidates = attackers<Side>(board, target, occ);
    if (!candidates) return 0;
    for (int pc = Side::PAWN; pc <= Side::KING; ++pc) {
        U64 sources = candidates & board.get_bitboard(pc);
        while (sources) {
            const U64 next = occ & ~(1ULL << pop_lsb(sources));
            const Square king = pc == Side::KING ? target : lsb(board.get_bitboard(Side::KING));
            if (attackers<Other<Side>>(board, king, next) & ~(1ULL << target)) continue;
            if (pc == Side::KING) return victim;

            // Take the least valuable legal attacker. Either side can stop.
            const bool promotes = pc == Side::PAWN && (target < 8 || target >= 56);
            const int cost = value[pc - Side::PAWN];
            const int bonus = promotes ? value[4] - cost : 0;
            const int reply = recapture<Other<Side>>(board, target, next, cost + bonus);
            return std::max(0, victim + bonus - reply);
        }
    }
    return 0;
}

// For a regular capture the target stays occupied. Ordering can supply the
// post-capture occupancy by clearing the source without modifying the board.
template<class Mover>
bool loses_material(Board& board, Move move, Piece attacker, U64 after) {
    if (move.get_flag() != Flag::REGULAR || move.get_capture() == Piece::NA) return false;
    const int captured = value[int(move.get_capture()) % 6];
    const int moved = value[int(attacker) % 6];
    return moved > captured && recapture<Other<Mover>>(board, move.get_to(), after, moved) > captured;
}

// Called after making a legal tactical move outside check. A check can force
// play away from the target, so keep it even if the local exchange loses.
template<class Mover>
bool prune(Board& board, Move move) {
    return loses_material<Mover>(board, move, board.get_board(move.get_to()), board.get_occ())
        && !board.get_checks<Other<Mover>>();
}
}
