#include "board.hpp"
#include "init.hpp"
#include <algorithm>
#include <charconv>
#include <sstream>
#include <stdexcept>

Context::Context(Board& b, bool turn, bool castling_rights[4]) {
    this->hash = turn * ZOBRIST::turn_rand;

    for (int i = 0; i < 4; ++i) {
        if (castling_rights[i]) rights |= 1U << i;
    }
    hash ^= ZOBRIST::castling[rights];

    for (int i = 0; i < 64; i++) {
        Piece pc = b.get_board(i);
        this->hash ^= ZOBRIST::piece_rands[(int)pc][i];
    }
}

namespace {
template<class Color>
bool possible_material(Board& board) {
    // Extra pieces require a missing pawn each. The original bishops
    // occupy opposite square colors, even when both are still present.
    constexpr U64 light = 0xAA55AA55AA55AA55ULL;
    const U64 bishops = board.get_bitboard(Color::BISHOP);
    const int promotions =
        std::max(0, pop_count(board.get_bitboard(Color::QUEEN)) - 1) +
        std::max(0, pop_count(board.get_bitboard(Color::ROOK)) - 2) +
        std::max(0, pop_count(board.get_bitboard(Color::KNIGHT)) - 2) +
        std::max(0, pop_count(bishops & light) - 1) +
        std::max(0, pop_count(bishops & ~light) - 1);
    return pop_count(board.get_bitboard(Color::PAWN)) + promotions <= 8;
}
}

Context Board::from_fen(std::string fen_str, bool& turn) {
    init_position();
    std::istringstream input(fen_str == "startpos" ? INITIAL_FEN : fen_str);
    std::string placement, side, castling, ep;
    if (!(input >> placement >> side >> castling >> ep) ||
        (side != "w" && side != "b") ||
        (castling != "-" && (castling.size() > 4 || castling.find_first_not_of("KQkq") != std::string::npos))) {
        throw std::invalid_argument("invalid FEN fields");
    }
    // Also accept four-field positions with no clock.
    U16 halfmoves = 0;
    std::string field;
    if (input >> field) {
        const auto end = field.data() + field.size();
        const auto [ptr, error] = std::from_chars(field.data(), end, halfmoves);
        if (error != std::errc{} || ptr != end) {
            throw std::invalid_argument("invalid halfmove clock");
        }
        if (!(input >> field)) throw std::invalid_argument("missing fullmove number");
        const auto last = field.data() + field.size();
        U64 fullmove = 0;
        const auto [next, ec] = std::from_chars(field.data(), last, fullmove);
        if (ec != std::errc{} || next != last || !fullmove || (input >> field)) {
            throw std::invalid_argument("invalid fullmove number or trailing FEN fields");
        }
    }
    turn = side == "w";
    if (ep != "-" && (ep.size() != 2 || ep[0] < 'a' || ep[0] > 'h' ||
                      ep[1] != (turn ? '6' : '3'))) {
        throw std::invalid_argument("invalid en passant target");
    }

    bitboards.fill(0);
    for (int sq = 0; sq < NUM_SQUARES; ++sq) set_board(sq, Piece::NA);

    int rank = 0, file = 0;
    bool previous_digit = false;
    for (char ch : placement) {
        if (ch == '/') {
            if (file != 8 || ++rank >= 8) throw std::invalid_argument("invalid FEN rank");
            file = 0;
        } else if ('1' <= ch && ch <= '8') {
            if (previous_digit) throw std::invalid_argument("adjacent FEN digits");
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
        previous_digit = '1' <= ch && ch <= '8';
    }
    if (rank != 7 || file != 8 || pop_count(get_bitboard(White::KING)) != 1 ||
        pop_count(get_bitboard(Black::KING)) != 1) {
        throw std::invalid_argument("invalid FEN board");
    }

    if (!possible_material<White>(*this) || !possible_material<Black>(*this)) {
        throw std::invalid_argument("impossible material count");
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
    // Each right requires the original king and a matching rook at home.
    if ((castling != "-" && pop_count(ctx.rights) != castling.size()) ||
        ((rights[0] || rights[1]) && get_board(White::KING_INITIAL_SQUARE) != Piece::WHITE_KING) ||
        ((rights[2] || rights[3]) && get_board(Black::KING_INITIAL_SQUARE) != Piece::BLACK_KING) ||
        (rights[0] && get_board(White::OO::ROOK_PRE) != Piece::WHITE_ROOK) ||
        (rights[1] && get_board(White::OOO::ROOK_PRE) != Piece::WHITE_ROOK) ||
        (rights[2] && get_board(Black::OO::ROOK_PRE) != Piece::BLACK_ROOK) ||
        (rights[3] && get_board(Black::OOO::ROOK_PRE) != Piece::BLACK_ROOK)) {
        throw std::invalid_argument("invalid castling rights");
    }
    if (ep != "-") {
        const auto target = string_to_square_num(ep[0], ep[1]);
        const auto pawn = turn ? Piece::BLACK_PAWN : Piece::WHITE_PAWN;
        const auto origin = target + (turn ? -8 : 8);
        if (halfmoves != 0 || get_board(origin) != Piece::NA || get_board(target) != Piece::NA ||
            get_board(target + (turn ? 8 : -8)) != pawn) {
            throw std::invalid_argument("impossible en passant history");
        }
        if (turn) set_en_passant<White>(ctx, target);
        else set_en_passant<Black>(ctx, target);
    }

    history.reset(ctx.hash, halfmoves);

    return ctx;
}

void Board::print() const {
    for (int i = 0; i < 64; i++) {
        std::cout << piece_to_char(this->get_board(i)) << ' ';
        if (i % 8 == 7) std::cout << "\033[1;32m" << (8 - i / 8) << "\033[0m" << '\n';
    }
    std::cout << "\033[1;32m" << "a b c d e f g h" << "\033[0m" << '\n';
}
