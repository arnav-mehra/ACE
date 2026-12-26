#include "board.hpp"
#include "core/assertion.hpp"

void Board::assert_board_consistency() {
    // BITBOARD self-consistency.

    // accidental aggregate miscalculation.
    chess_assert(
        "WHITE_AGGREGATE",
        bitboards[(int)Piece::WHITE_ALL] == (
            bitboards[(int)Piece::WHITE_PAWN]
            | bitboards[(int)Piece::WHITE_KNIGHT]
            | bitboards[(int)Piece::WHITE_BISHOP]
            | bitboards[(int)Piece::WHITE_ROOK]
            | bitboards[(int)Piece::WHITE_QUEEN]
            | bitboards[(int)Piece::WHITE_KING]
        )
    );
    chess_assert(
        "BLACK_AGGREGATE",
        bitboards[(int)Piece::BLACK_ALL] == (
            bitboards[(int)Piece::BLACK_PAWN]
            | bitboards[(int)Piece::BLACK_KNIGHT]
            | bitboards[(int)Piece::BLACK_BISHOP]
            | bitboards[(int)Piece::BLACK_ROOK]
            | bitboards[(int)Piece::BLACK_QUEEN]
            | bitboards[(int)Piece::BLACK_KING]
        )
    );

    // accidental piece non-removal or addition.
    // if piece overlap, additional +1 to pop_count.
    chess_assert(
        "WHITE_EXCLUSIVITY",
        pop_count(bitboards[(int)Piece::WHITE_ALL]) == (
            pop_count(bitboards[(int)Piece::WHITE_PAWN])
            + pop_count(bitboards[(int)Piece::WHITE_KNIGHT])
            + pop_count(bitboards[(int)Piece::WHITE_BISHOP])
            + pop_count(bitboards[(int)Piece::WHITE_ROOK])
            + pop_count(bitboards[(int)Piece::WHITE_QUEEN])
            + pop_count(bitboards[(int)Piece::WHITE_KING])
        )
    );
    chess_assert(
        "BLACK_EXCLUSIVITY",
        pop_count(bitboards[(int)Piece::BLACK_ALL]) == (
            pop_count(bitboards[(int)Piece::BLACK_PAWN])
            + pop_count(bitboards[(int)Piece::BLACK_KNIGHT])
            + pop_count(bitboards[(int)Piece::BLACK_BISHOP])
            + pop_count(bitboards[(int)Piece::BLACK_ROOK])
            + pop_count(bitboards[(int)Piece::BLACK_QUEEN])
            + pop_count(bitboards[(int)Piece::BLACK_KING])
        )
    );
    chess_assert(
        "COLOR_EXCLUSIVITY",
        0ULL == (
            bitboards[(int)Piece::BLACK_ALL]
            & bitboards[(int)Piece::WHITE_ALL]
        )
    );

    // BOARD vs. BITBOARD consistency.

    // presence
    for (int pc = (int)Piece::WHITE_PAWN; pc <= (int)Piece::BLACK_KING; pc++) {
        U64 cpy = bitboards[pc];
        while (cpy) {
            int sq = pop_lsb(cpy);
            std::string name = PIECE_NAMES[pc] + " PRESENCE AT " + std::to_string(sq);
            chess_assert(name, this->get_board(sq) == (Piece)pc);
        }
    }
    // void
    U64 void_bits = ~(this->get_bitboard(Piece::BLACK_ALL) | this->get_bitboard(Piece::WHITE_ALL));
    while (void_bits) {
        int sq = pop_lsb(void_bits);
        std::string name = "VOID AT " + std::to_string(sq);
        chess_assert(name, this->get_board(sq) == Piece::NA);
    }

    // OTHER

    // accidental piece creation.
    chess_assert(
        "WHITE OVERFLOW",
        pop_count(bitboards[(int)Piece::WHITE_ALL]) <= 16
    );
    chess_assert(
        "BLACK OVERFLOW",
        pop_count(bitboards[(int)Piece::BLACK_ALL]) <= 16
    );
    chess_assert(
        "WHITE PAWN OVERFLOW",
        pop_count(bitboards[(int)Piece::WHITE_PAWN]) <= 8
    );
    chess_assert(
        "BLACK PAWN OVERFLOW",
        pop_count(bitboards[(int)Piece::BLACK_PAWN]) <= 8
    );

    // success("ASSERTIONS PASSED!");
}

bool Board::operator==(Board &b) {
    for (int i = 0; i < NUM_SQUARES; i++) {
        if (b.get_board(i) != this->get_board(i)) {
            std::cout << "NOT EQUAL: square " << i << "\n";
            return false;
        }
    }
    for (int i = 0; i < NUM_BITBOARDS; i++) {
        if (b.get_bitboard(i) != this->get_bitboard(i)) {
            std::cout << "NOT EQUAL: bitboard " << PIECE_NAMES[i] << "\n";
            return false;
        }
    }
    return true;
}


bool Board::locked_pawns() const {
    const U64 white = bitboards[White::PAWN], black = bitboards[Black::PAWN];
    const U64 pushes = shift<White::FORWARD>(white) | shift<Black::FORWARD>(black);
    if (pushes & ~(white | black)) return false;

    // Ignore the opposing king to overestimate mobility. If neither king can
    // reach an enemy pawn even then, the wall can never change or give check.
    auto sealed = [](U64 king, U64 friendly, U64 enemy, const U64* attacks) {
        U64 blocked = 0;
        for (U64 pawns = enemy; pawns; ) blocked |= attacks[pop_lsb(pawns)];
        if (blocked & (friendly | king)) return false;
        U64 pending = king;
        blocked |= friendly;
        while (pending) {
            const auto sq = pop_lsb(pending);
            blocked |= 1ULL << sq;
            pending |= MAPPED_MOVES::KING_MOVES[sq] & ~blocked;
            if (pending & enemy) return false;
        }
        return true;
    };
    return sealed(bitboards[White::KING], white, black, Black::PAWN_ATTACKS) &&
           sealed(bitboards[Black::KING], black, white, White::PAWN_ATTACKS);
}
