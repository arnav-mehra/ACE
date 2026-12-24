#pragma once

#include "core/conversion.hpp"
#include "zobrist.hpp"

class Board;

struct Context {
    U64 moved;
    U64 hash; // zobrist hash
    Square en_passant;

    Context();
    Context(Board& b, bool turn, bool castling_rights[4]);

    void toggle_hash_turn();
    void toggle_hash_piece(Piece, Square);
    void toggle_castling_rights(Square);

    template<class Color> void set_en_passant(Piece, Square from, Square to);

    template<class Castle> U64 moved_castling_pieces();

    void print() const {
        std::cout << "moved:\n";
        printBB(moved);
        std::cout << "hash: " << std::hex << hash << '\n';
        std::cout << "en_passant: " << std::hex << en_passant << '\n';
    }
};

inline void Context::toggle_hash_turn() {
    hash ^= ZOBRIST::turn_rand;
}

inline void Context::toggle_hash_piece(Piece pc, Square sq) {
    hash ^= ZOBRIST::piece_rands[(int)pc][(int)sq];
}

inline void Context::toggle_castling_rights(Square sq) {
    constexpr U64 CASTLING_MASK = (
          (1ULL << White::OO ::ROOK_PRE)
        | (1ULL << White::OOO::ROOK_PRE)
        | (1ULL << White::OO ::KING_PRE)
        | (1ULL << Black::OO ::ROOK_PRE)
        | (1ULL << Black::OOO::ROOK_PRE)
        | (1ULL << Black::OO ::KING_PRE)
    );
    U64 prev = moved;
    moved |= (1ULL << (int)sq); // permanently mark sq as moved from
    U64 delta = (prev ^ moved) & CASTLING_MASK;
    hash ^= delta;
}

template<class Color>
void Context::set_en_passant(Piece pc, Square from, Square to) {
    bool is_pawn     = pc == (Piece)Color::PAWN;
    bool is_double   = from + Color::FORWARD + Color::FORWARD == to;
    this->en_passant = (is_pawn & is_double) * (from + Color::FORWARD);
}

template<class Castle>
U64 Context::moved_castling_pieces() {
    constexpr U64 CASTLING_MASK = (
          (1ULL << (int)Castle::KING_PRE)
        | (1ULL << (int)Castle::ROOK_PRE)
    );
    return CASTLING_MASK & moved;
}
