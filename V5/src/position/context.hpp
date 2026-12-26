#pragma once

#include "core/conversion.hpp"
#include "zobrist.hpp"
#include <array>

class Board;

struct Context {
    // KQkq, in FEN order. Either a rook move or a capture on its home
    // square revokes that right. Moving a king revokes both of its rights.
    static constexpr auto lost_rights = [] {
        std::array<U8, 64> masks{};
        masks[White::OO::ROOK_PRE] = 1;
        masks[White::OOO::ROOK_PRE] = 2;
        masks[White::KING_INITIAL_SQUARE] = 3;
        masks[Black::OO::ROOK_PRE] = 4;
        masks[Black::OOO::ROOK_PRE] = 8;
        masks[Black::KING_INITIAL_SQUARE] = 12;
        return masks;
    }();

    U64 hash = 0;
    Square en_passant = 0;
    U8 rights = 0;

    Context() = default;
    Context(Board& b, bool turn, bool castling_rights[4]);

    void toggle_hash_turn();
    void toggle_hash_piece(Piece, Square);
    void update_castling_rights(Square from, Square to) {
        const U8 next = rights & ~(lost_rights[from] | lost_rights[to]);
        hash ^= ZOBRIST::castling[rights] ^ ZOBRIST::castling[next];
        rights = next;
    }

    void clear_en_passant() {
        if (en_passant) hash ^= ZOBRIST::ep_file[en_passant % 8];
        en_passant = 0;
    }

    void print() const {
        const auto flags = std::cout.flags();
        std::cout << "castling rights: " << int(rights) << '\n';
        std::cout << "hash: " << std::hex << hash << '\n';
        std::cout << "en_passant: " << std::hex << en_passant << '\n';
        std::cout.flags(flags);
    }
};

inline void Context::toggle_hash_turn() {
    hash ^= ZOBRIST::turn_rand;
}

inline void Context::toggle_hash_piece(Piece pc, Square sq) {
    hash ^= ZOBRIST::piece_rands[(int)pc][(int)sq];
}
