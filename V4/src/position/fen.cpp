#include "board.hpp"
#include <sstream>
#include <stdexcept>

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

Context Board::from_fen(std::string fen_str, bool& turn) {
    std::istringstream input(fen_str == "startpos" ? INITIAL_FEN : fen_str);
    std::string placement, side, castling, ep;
    if (!(input >> placement >> side >> castling >> ep) ||
        (side != "w" && side != "b") ||
        (castling != "-" && (castling.size() > 4 || castling.find_first_not_of("KQkq") != std::string::npos))) {
        throw std::invalid_argument("invalid FEN fields");
    }
    turn = side == "w";
    if (ep != "-" && (ep.size() != 2 || ep[0] < 'a' || ep[0] > 'h' ||
                      ep[1] != (turn ? '6' : '3'))) {
        throw std::invalid_argument("invalid en passant target");
    }

    bitboards.fill(0);
    for (int sq = 0; sq < NUM_SQUARES; ++sq) set_board(sq, Piece::NA);

    int rank = 0, file = 0;
    for (char ch : placement) {
        if (ch == '/') {
            if (file != 8 || ++rank >= 8) throw std::invalid_argument("invalid FEN rank");
            file = 0;
        } else if ('1' <= ch && ch <= '8') {
            file += ch - '0';
        } else {
            const Piece pc = char_to_piece(ch);
            if (file >= 8 || pc == Piece::NA ||
                ((ch == 'p' || ch == 'P') && (rank == 0 || rank == 7))) {
                throw std::invalid_argument("invalid FEN piece");
            }
            const int sq = rank * 8 + file++;
            bitboards[int(pc)] |= 1ULL << sq;
            set_board(sq, pc);
        }
    }
    if (rank != 7 || file != 8 || pop_count(get_bitboard(White::KING)) != 1 ||
        pop_count(get_bitboard(Black::KING)) != 1) {
        throw std::invalid_argument("invalid FEN board");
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

    if (turn ? get_checks<Black>() : get_checks<White>()) {
        throw std::invalid_argument("opposing king is in check");
    }
    bool rights[4] = {
        castling.find('K') != std::string::npos,
        castling.find('Q') != std::string::npos,
        castling.find('k') != std::string::npos,
        castling.find('q') != std::string::npos
    };
    Context ctx(*this, turn, rights);
    if (ep != "-") {
        ctx.en_passant = string_to_square_num(ep[0], ep[1]);
        const auto pawn = turn ? Piece::BLACK_PAWN : Piece::WHITE_PAWN;
        if (get_board(ctx.en_passant) != Piece::NA ||
            get_board(ctx.en_passant + (turn ? 8 : -8)) != pawn) {
            throw std::invalid_argument("missing en passant pawn");
        }
    }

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
