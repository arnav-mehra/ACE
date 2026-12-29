// PAWNS: singles, doubles, promos, captures, promo-captures

template<class Color, GenType Gn>
void Board::gen_pawn_moves(MoveList &moves, Context& ctx, U64 filter) {
    if (Gn == GenType::PSEUDOS) {
        gen_pawn_moves<Color, GenType::CAPTURES>(moves, ctx, filter & get_bitboard(Color::OPP_ALL));
        gen_pawn_moves<Color, GenType::QUIETS  >(moves, ctx, filter & get_unocc());
        return;
    }

    U64 promo_pawns = this->bitboards[Color::PAWN] & Color::PAWN_FINAL_RANK;
    U64 reg_pawns   = this->bitboards[Color::PAWN] & ~Color::PAWN_FINAL_RANK;

    if constexpr (Gn == GenType::QUIETS || Gn == GenType::BLOCKS) {
        // A double push can block a check even when its first step cannot.
        const U64 first_step = shift<Color::FORWARD>(reg_pawns) & get_unocc();
        U64 singles = first_step & filter;
        U64 doubles = shift<Color::FORWARD>(first_step) & filter & Color::PAWN_DOUBLE_RANK;

        while (singles) {
            Square to = pop_lsb(singles);
            Square from = to - Color::FORWARD;
            moves.add(Move::make<Flag::REGULAR>(from, to), Piece::NA, false);
        }
        while (doubles) {
            Square to = pop_lsb(doubles);
            Square from = to - 2 * Color::FORWARD;
            moves.add(Move::make<Flag::REGULAR>(from, to), Piece::NA, false);
        }
    }

    if constexpr (Gn == GenType::QUIETS || Gn == GenType::BLOCKS || Gn == GenType::TACTICAL) {
        if (promo_pawns) [[unlikely]] {
            const U64 destinations = Gn == GenType::TACTICAL ? get_unocc() : filter;
            U64 promos = shift<Color::FORWARD>(promo_pawns) & destinations;
            while (promos) {
                Square to = pop_lsb(promos);
                Square from = to - Color::FORWARD;
                moves.add_promos<Color>(from, to);
            }
        }
    }

    if constexpr (Gn == GenType::CAPTURES || Gn == GenType::TACTICAL || Gn == GenType::BLOCKS) {
        U64 non_left_opp  = filter & NON_LEFT_PIECES;
        U64 non_right_opp = filter & NON_RIGHT_PIECES;

        U64 left_caps  = shift<(int)Color::FORWARD_LEFT >(reg_pawns) & non_right_opp;
        U64 right_caps = shift<(int)Color::FORWARD_RIGHT>(reg_pawns) & non_left_opp;

        while (left_caps) {
            Square to = pop_lsb(left_caps);
            Square from = to - (Square)Color::FORWARD_LEFT;
            moves.add(Move::make<Flag::REGULAR>(from, to), get_board(to), false);
        }
        while (right_caps) {
            Square to = pop_lsb(right_caps);
            Square from = to - (Square)Color::FORWARD_RIGHT;
            moves.add(Move::make<Flag::REGULAR>(from, to), get_board(to), false);
        }

        if (promo_pawns) [[unlikely]] {
            U64 left_cap_promos  = shift<(int)Color::FORWARD_LEFT >(promo_pawns) & non_right_opp;
            U64 right_cap_promos = shift<(int)Color::FORWARD_RIGHT>(promo_pawns) & non_left_opp;

            while (left_cap_promos) {
                Square to = pop_lsb(left_cap_promos);
                Square from = to - (Square)Color::FORWARD_LEFT;
                moves.add_promos<Color>(from, to, get_board(to));
            }
            while (right_cap_promos) {
                Square to = pop_lsb(right_cap_promos);
                Square from = to - (Square)Color::FORWARD_RIGHT;
                moves.add_promos<Color>(from, to, get_board(to));
            }
        }

        // En passant can remove a checker on a different square from the destination.
        if (ctx.en_passant) {
            U64 pot_l_attackers = 1ULL << (ctx.en_passant - Color::FORWARD_RIGHT);
            U64 pot_r_attackers = 1ULL << (ctx.en_passant - Color::FORWARD_LEFT );
            U64 pot_attackers = (pot_l_attackers & NON_RIGHT_PIECES) | (pot_r_attackers & NON_LEFT_PIECES);
            U64 attackers = pot_attackers & reg_pawns;

            while (attackers) {
                U64 from = pop_lsb(attackers);
                U64 to = ctx.en_passant;
                moves.add(Move::make<Flag::EN_PASSANT>(from, to), Piece(Color::OPP_PAWN), false);
            }
        }
    }
}

// PIECES

template<class Color, Piece Pc>
U64 Board::gen_piece_attacks(Square from_sq) {
    return Pc == (Piece)Color::QUEEN  ? KMAGICS::get_q_attacks(from_sq, this->get_occ())
         : Pc == (Piece)Color::BISHOP ? KMAGICS::get_b_attacks(from_sq, this->get_occ())
         : Pc == (Piece)Color::ROOK   ? KMAGICS::get_r_attacks(from_sq, this->get_occ())
         : Pc == (Piece)Color::KNIGHT ? MAPPED_MOVES::get_n_attacks(from_sq)
         : Pc == (Piece)Color::KING   ? MAPPED_MOVES::get_k_attacks(from_sq)
         : Pc == (Piece)Color::PAWN   ? Color::PAWN_ATTACKS[from_sq]
         : 0ULL;
}

template<class Color, Piece Pc>
void Board::_gen_piece_moves(MoveList &moves, U64 filter, Square from_sq) {
    U64 attacks = this->gen_piece_attacks<Color, Pc>(from_sq);
    U64 to_bb = attacks & filter;
    while (to_bb) {
        Square to_sq = pop_lsb(to_bb);
        const Piece captured = get_board(to_sq);
        moves.add(Move::make<Flag::REGULAR>(from_sq, to_sq), captured, captured == Piece::NA);
    }
}

template<class Color, Piece Pc>
void Board::gen_piece_moves(MoveList &moves, U64 filter) {
    U64 from_bb = this->get_bitboard(Pc);

    if constexpr (Pc == (Piece)Color::KING) {
        Square from_sq = lsb(from_bb);
        this->_gen_piece_moves<Color, Pc>(moves, filter, from_sq);
    }
    else {
        while (from_bb) {
            Square from_sq = pop_lsb(from_bb);
            this->_gen_piece_moves<Color, Pc>(moves, filter, from_sq);
        }
    }
}

// Only ordinary moves outside check can bypass full generation. The search
// still tests king safety after making the move.
template<class Color>
bool Board::pseudo_legal_regular(Move move) {
    if (move.get_flag() != Flag::REGULAR) return false;
    const auto from = move.get_from(), to = move.get_to();
    const U64 target = move.get_to_bit();
    const auto own = get_bitboard(Color::ALL);
    if (!(own & move.get_from_bit()) || (own & target) ||
        (get_bitboard(Color::OPP_KING) & target)) return false;
    const auto pc = get_board(from);
    const auto captured = get_board(to);
    if (captured != move.get_capture() ||
        bool(move.get_reversable()) != (captured == Piece::NA && pc != Piece(Color::PAWN))) return false;
    switch (pc) {
    case Piece(Color::PAWN):
        if (target & Color::FINAL_RANK) return false;
        if (captured != Piece::NA) return Color::PAWN_ATTACKS[from] & target;
        return to == from + Color::FORWARD ||
               ((target & Color::PAWN_DOUBLE_RANK) && to == from + 2 * Color::FORWARD &&
                get_board(from + Color::FORWARD) == Piece::NA);
    case Piece(Color::KNIGHT): return gen_piece_attacks<Color, Piece(Color::KNIGHT)>(from) & target;
    case Piece(Color::BISHOP): return gen_piece_attacks<Color, Piece(Color::BISHOP)>(from) & target;
    case Piece(Color::ROOK):   return gen_piece_attacks<Color, Piece(Color::ROOK)>(from) & target;
    case Piece(Color::QUEEN):  return gen_piece_attacks<Color, Piece(Color::QUEEN)>(from) & target;
    case Piece(Color::KING):   return gen_piece_attacks<Color, Piece(Color::KING)>(from) & target;
    default: return false;
    }
}

// CASTLES

template<class Color, class Castle>
void Board::gen_castle(MoveList& moves, Context& ctx) {
    if (!(ctx.rights & Context::lost_rights[Castle::ROOK_PRE])) return;
    if (Castle::EMPTY_MASK & get_occ()) return;
    if (!(get_bitboard(Color::ROOK) & (1ULL << Castle::ROOK_PRE))) return;
    moves.add_castle<Castle>(!castling_checks<Color, Castle>());
}

// GENS

template<class Color, GenType Gn>
void Board::gen_moves(MoveList& moves, Context& ctx, const KingSafety* safety) {
    constexpr bool captures_only = Gn == GenType::CAPTURES || Gn == GenType::TACTICAL;
    U64 filter = captures_only           ? this->get_bitboard(Color::OPP_ALL)
               : Gn == GenType::QUIETS   ? this->get_unocc()
               : Gn == GenType::PSEUDOS  ? ~this->get_bitboard(Color::ALL)
               : 0ULL;

    const U64 king_filter = filter;
    if constexpr (Gn == GenType::PSEUDOS) {
        if (safety && safety->checkers) {
            // Only the king can escape double check. Otherwise capture or block.
            const U64 checkers = safety->checkers;
            filter &= pop_count(checkers) > 1 ? 0ULL : get_check_blocks<Color>(checkers);
        }
    }

    this->gen_pawn_moves <Color, Gn>(moves, ctx, filter);

    this->gen_piece_moves<Color, (Piece)Color::KNIGHT>(moves, filter);
    this->gen_piece_moves<Color, (Piece)Color::BISHOP>(moves, filter);
    this->gen_piece_moves<Color, (Piece)Color::ROOK  >(moves, filter);
    this->gen_piece_moves<Color, (Piece)Color::QUEEN >(moves, filter);
    this->gen_piece_moves<Color, (Piece)Color::KING  >(moves, king_filter);

    if constexpr (Gn == GenType::QUIETS || Gn == GenType::PSEUDOS) {
        if (safety ? !safety->checkers : !get_checks<Color>()) {
            this->gen_castle<Color, typename Color::OO >(moves, ctx);
            this->gen_castle<Color, typename Color::OOO>(moves, ctx);
        }
    }
}

template<class Color>
void Board::resolve_metadata(Move& move) {
    const auto flag = move.get_flag();
    const Piece captured = flag == Flag::EN_PASSANT
        ? Piece(Color::OPP_PAWN) : get_board(move.get_to());
    const bool reversible = flag == Flag::CASTLE ||
        (flag == Flag::REGULAR && captured == Piece::NA &&
         get_board(move.get_from()) != Piece(Color::PAWN));
    move.set_metadata(captured, reversible);
}

template<class Color>
bool Board::can_claim_by_move(Context& ctx) {
    if (!history.possible_claim_next()) return false;
    MoveList quiet;
    gen_moves<Color, GenType::QUIETS>(quiet, ctx);
    for (Move& move : quiet.view()) {
        if (!move.get_reversable()) continue;
        do_generated_move<Color>(move, ctx);
        const bool claim = !get_checks<Color>() && history.is_draw();
        undo_move<Color>(move);
        if (claim) return true;
    }
    return false;
}

template<class Color>
bool Board::has_legal_move(Context& ctx, KingSafety safety) {
    // An unpinned pawn with an empty square ahead rules out stalemate.
    // This avoids generating every quiet move at most search leaves.
    const U64 pushers = get_bitboard(Color::PAWN) & shift<Color::BACKWARD>(get_unocc());
    if (pushers & ~safety.sensitive) return true;

    return first_legal_move<Color>(ctx).get_raw() != 0;
}

template<class Color>
Move Board::first_legal_move(Context& ctx) {
    MoveList moves;
    gen_moves<Color, GenType::PSEUDOS>(moves, ctx);
    for (Move& move : moves.view()) {
        do_generated_move<Color>(move, ctx);
        const bool legal = !get_checks<Color>();
        undo_move<Color>(move);
        if (legal) return move;
    }
    return {};
}

template<class Color>
Flag Board::derive_flag(Square from, Square to) {
    Piece piece = this->get_board(from);

    bool is_capture = this->get_board(to) != Piece::NA;
    bool is_promo = (piece == (Piece)Color::PAWN)
                    && ((1ULL << to) & Color::FINAL_RANK);
    if (is_capture && is_promo) return Flag::QUEEN_PROMO;
    if (is_capture) return Flag::REGULAR;
    if (is_promo) return Flag::QUEEN_PROMO;

    // bool is_en_passant = (piece == (Piece)Color::PAWN)
    //                      && (to == this->en_passant);
    // if (is_en_passant) return Flag::EN_PASSANT;

    bool is_short_castle = (piece == (Piece)Color::KING)
                           && (to - from == 2);
    if (is_short_castle) return Flag::CASTLE;

    bool is_long_castle = (piece == (Piece)Color::KING)
                          && (from - to == 2);
    if (is_long_castle) return Flag::CASTLE;

    return Flag::REGULAR;
}
