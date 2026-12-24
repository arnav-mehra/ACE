#include "board.hpp"
#include <cstdio>

Context::Context(Board& b, bool turn, bool castling_rights[4]) {
    this->en_passant = 0;

    this->hash = turn * ZOBRIST::turn_rand;

    U64 castling_state = (
          (1ULL << White::OO::ROOK_PRE ) * (1 - castling_rights[0])
        | (1ULL << White::OOO::ROOK_PRE) * (1 - castling_rights[1])
        | (1ULL << Black::OO::ROOK_PRE ) * (1 - castling_rights[2])
        | (1ULL << Black::OOO::ROOK_PRE) * (1 - castling_rights[3])
    );
    this->moved = castling_state;
    this->hash ^= castling_state;

    for (int i = 0; i < 64; i++) {
        Piece pc = b.get_board(i);
        this->hash ^= ZOBRIST::piece_rands[(int)pc][i];
    }
}

Context::Context() {}

#define MAX_FEN_BOARD_LENGTH 90
#define MAX_FEN_CASTLING_LENGTH 4
#define MAX_FEN_EN_PASSANT_LENGTH 2

Context Board::from_fen(std::string fen_str, bool& turn) {
    if (fen_str.compare("startpos") == 0) {
        fen_str = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    }

    // Dissect String

    char fen_board[MAX_FEN_BOARD_LENGTH + 1];
    char castling[MAX_FEN_CASTLING_LENGTH + 1];
    char en_passant[MAX_FEN_EN_PASSANT_LENGTH + 1];
    char turn_char;
    int halfmove, fullmove;

    std::sscanf(
        fen_str.c_str(),
        "%s %c %s %s %d %d",
        fen_board, &turn_char,
        castling, en_passant,
        &halfmove, &fullmove
    );

    turn = turn_char == 'w';

    // std::cout << "IN: " << fen_str << '\n'
    //           << "FB: " << fen_board << '\n'
    //           << "TN: " << turn << '\n'
    //           << "CL: " << castling << '\n'
    //           << "EN: " << en_passant << '\n'
    //           << "HM: " << halfmove << '\n'
    //           << "FM: " << fullmove << '\n';

    // Init board & bitboards

    for (int i = 0; i < 64; i++) this->set_board(i, Piece::NA);
    for (U64 &x : bitboards) x = 0ULL;

    // Set board & bitboards

    int i = 0;
    for (char ch : fen_board) {
        if (ch == '\0') break;
        else if ('1' <= ch && ch <= '9') {
            i += ch - '0';
        } else if (ch != '/') {
            Piece pc = char_to_piece(ch);
            this->bitboards[(int) pc] |= 1ULL << i;
            this->set_board(i++, pc);
        }
    }

    bitboards[(int)Piece::WHITE_ALL] = (
          bitboards[(int)Piece::WHITE_PAWN]
        | bitboards[(int)Piece::WHITE_KNIGHT]
        | bitboards[(int)Piece::WHITE_BISHOP]
        | bitboards[(int)Piece::WHITE_ROOK]
        | bitboards[(int)Piece::WHITE_QUEEN]
        | bitboards[(int)Piece::WHITE_KING]
    );
    bitboards[(int)Piece::BLACK_ALL] = (
          bitboards[(int)Piece::BLACK_PAWN]
        | bitboards[(int)Piece::BLACK_KNIGHT]
        | bitboards[(int)Piece::BLACK_BISHOP]
        | bitboards[(int)Piece::BLACK_ROOK]
        | bitboards[(int)Piece::BLACK_QUEEN]
        | bitboards[(int)Piece::BLACK_KING]
    );

    // Init context for castling rights + zobrist hashing.

    std::string c = std::string(castling);
    auto not_found = std::string::npos;
    bool castling_rights[4] = {
        c.find("K") != not_found,
        c.find("Q") != not_found,
        c.find("k") != not_found,
        c.find("q") != not_found
    };

    Context ctx = Context(*this, turn == 'w', castling_rights);

    // Set en passant

    if (en_passant[0] == '-') {
        ctx.en_passant = 0;
    } else {
        ctx.en_passant = string_to_square_num(en_passant[0], en_passant[1]);
    }

    // clear/reset draw table with new context

    history.reset(ctx.hash);

    return ctx;
}

void Board::print() const {
    for (int i = 0; i < 64; i++) {
        std::cout << piece_to_char(this->get_board(i)) << ' ';
        if (i % 8 == 7) std::cout << "\033[1;32m" << (8 - i / 8) << "\033[0m" << '\n';
    }
    std::cout << "\033[1;32m" << "a b c d e f g h" << "\033[0m" << '\n';
}
