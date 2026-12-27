#pragma once

#include "core/types.hpp"
#include "core/movelist.hpp"
#include "board_array.hpp"
#include "context.hpp"
#include "draw_history.hpp"
#include "kmagics.hpp"
#include "mapped_moves.hpp"

#include <array>
#include <type_traits>
#include <string>

class Board {
    std::array<U64, NUM_BITBOARDS> bitboards; // [Piece]
    BoardArr board;
    DrawHistory history;

public:
    Board() {}
    const DrawHistory& draw_history() const { return history; }

    Context do_null_move(Context ctx) {
        ctx.toggle_hash_turn();
        ctx.clear_en_passant();
        history.push_null(ctx.hash);
        return ctx;
    }

    void undo_null_move() { history.pop_position(); }

    // getters + setters

    template<typename Sq>
    Piece get_board(Sq sq) const {
        return board.get((int)sq);
    }

    template<typename Sq, typename Pc>
    void set_board(Sq sq, Pc pc) {
        board.set((int)sq, (Piece)pc);
    }

    template<typename Pc>
    U64& get_bitboard(Pc pc) {
        return this->bitboards[(int)pc];
    }

    U64 get_occ() const {
        return bitboards[Black::ALL] | bitboards[White::ALL];
    }

    U64 get_unocc() {
        return ~this->get_occ();
    }

    bool insufficient_material() const {
        if (bitboards[White::PAWN] | bitboards[Black::PAWN] |
            bitboards[White::ROOK] | bitboards[Black::ROOK] |
            bitboards[White::QUEEN] | bitboards[Black::QUEEN]) return false;

        const U64 knights = bitboards[White::KNIGHT] | bitboards[Black::KNIGHT];
        const U64 bishops = bitboards[White::BISHOP] | bitboards[Black::BISHOP];
        if (knights) return !bishops && pop_count(knights) == 1;

        // Bare kings or bishops confined to one square color, including promotions.
        constexpr U64 light = 0xAA55AA55AA55AA55ULL;
        return !(bishops & light) || !(bishops & ~light);
    }

    bool dead_position(const Context& ctx) const {
        if (!(bitboards[White::PAWN] | bitboards[Black::PAWN])) return insufficient_material();
        if (ctx.en_passant || (bitboards[White::ALL] & ~(bitboards[White::KING] | bitboards[White::PAWN])) ||
            (bitboards[Black::ALL] & ~(bitboards[Black::KING] | bitboards[Black::PAWN]))) return false;
        return locked_pawns();
    }

    // board.cpp

    void assert_board_consistency();
    bool operator==(Board &b);

    // fen.cpp

    Context from_fen(std::string fen_str, bool& turn);
    void print() const;
    template<class> Flag derive_flag(Square from, Square to);

    // Valid only for moves generated from this parent position.
    struct KingSafety {
        U64 checkers;
        U64 sensitive;

        bool needs_check(Move move) const {
            return move.get_flag() != Flag::REGULAR || (move.get_from_bit() & sensitive);
        }
    };

    template<class Color> KingSafety king_safety();

    // movegen.tpp

    template<class Color> bool pseudo_legal_regular(Move move);
    template<class Color> bool can_claim_by_move(Context&);
    template<class Color> Move first_legal_move(Context&);
    template<class Color> bool has_legal_move(Context& ctx) {
        return has_legal_move<Color>(ctx, king_safety<Color>());
    }
    template<class Color> bool has_legal_move(Context&, KingSafety);
    template<class Color, GenType> void gen_moves(MoveList&, Context&, const KingSafety* = nullptr);

    // do_move.tpp && undo_move.tpp

    template<class Color> Context do_move(Move&, Context&);
    // Requires a move generated for the current position, with its metadata intact.
    template<class Color> Context do_generated_move(Move&, Context&);
    template<class Color> void undo_move(Move&);

    // checks.tpp

    template<class> U64 get_checks();

private:
    bool locked_pawns() const;

    // movegen.tpp

    template<class, GenType>   void gen_pawn_moves(MoveList&, Context&, U64 filter);
    template<class, Piece> U64  gen_piece_attacks(Square from_sq);
    template<class, Piece> void _gen_piece_moves(MoveList&, U64 filter, Square from_sq);
    template<class, Piece> void gen_piece_moves(MoveList&, U64 filter);
    template<class Color, class Castle> U64 castling_checks();
    template<class Color, class Castle> void gen_castle(MoveList&, Context&);

    // do_move.tpp

    template<class Color> void resolve_metadata(Move&);
    template<class Color> void set_en_passant(Context&, Square target);
    template<class Color> void remove_piece(Context&, Square, Piece, Piece col_all);
    template<class Color> void remove_piece(Square, Piece, Piece col_all);

    template<class Color> void add_piece(Context&, Square, Piece, Piece col_all);
    template<class Color> void add_piece(Square, Piece, Piece col_all);

    template<class Color> void move_piece(Context&, Piece pc, Square from, Square to);
    template<class Color> void move_piece(Piece pc, Square from, Square to);

    template<class Color>  void do_regular   (Context& ctx, Piece pc, Piece capt, Square from, Square to);
    template<class Color>  void do_en_passant(Context&, Square from, Square to);
    template<class Color>  void do_promo     (Context& ctx, Flag flag, Piece capt, Square from, Square to);
    template<class Color, class Castle> void do_castle(Context&);

    // undo_move.tpp

    template<class Color> void undo_regular   (Piece pc, Piece capt, Square from, Square to);
    template<class Color> void undo_en_passant(Square from, Square to);
    template<class Color> void undo_promo     (Flag, Piece capt, Square from, Square to);
    template<class Color, class Castle> void undo_castle();

    // checks.tpp

    template<class Color> U64 get_opp_attacks();
    template<class Color> U64 get_check_blocks(U64 checks);
    template<class Color> U64 non_slider_checks(Square king);
    template<class Color> U64 slider_attackers(Square king, U64 occupied);
};

#include "checks.tpp"
#include "movegen.tpp"
#include "do_move.tpp"
#include "undo_move.tpp"
