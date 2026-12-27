template<class Color, class Castle>
U64 Board::castling_checks() {
    U64 occ_wo_king = this->get_occ() & ~this->bitboards[(int)Color::KING];

    U64 rook_risks = 0ULL, bishop_risks = 0ULL;
    for (Square sq : Castle::NON_CHECKS) {
        rook_risks   |= KMAGICS::get_r_attacks(sq, occ_wo_king);
        bishop_risks |= KMAGICS::get_b_attacks(sq, occ_wo_king);
    }
    U64 queen_risks = rook_risks | bishop_risks;

    U64 pawn_attacks   = Castle::PAWN_RISKS   & this->get_bitboard(Color::OPP_PAWN);
    U64 knight_attacks = Castle::KNIGHT_RISKS & this->get_bitboard(Color::OPP_KNIGHT);
    U64 king_attacks   = Castle::KING_RISKS   & this->get_bitboard(Color::OPP_KING);

    U64 bishop_attackers = bishop_risks & this->get_bitboard(Color::OPP_BISHOP);
    U64 rook_attackers   = rook_risks   & this->get_bitboard(Color::OPP_ROOK);
    U64 queen_attackers  = queen_risks  & this->get_bitboard(Color::OPP_QUEEN);

    return pawn_attacks | knight_attacks | king_attacks
         | bishop_attackers | rook_attackers | queen_attackers;
}

template<class Color>
U64 Board::non_slider_checks(Square king) {
    return (Color::PAWN_ATTACKS[king] & get_bitboard(Color::OPP_PAWN))
         | (MAPPED_MOVES::get_n_attacks(king) & get_bitboard(Color::OPP_KNIGHT))
         | (MAPPED_MOVES::get_k_attacks(king) & get_bitboard(Color::OPP_KING));
}

template<class Color>
U64 Board::slider_attackers(Square king, U64 occupied) {
    const U64 queens = get_bitboard(Color::OPP_QUEEN);
    return (KMAGICS::get_r_attacks(king, occupied) & (get_bitboard(Color::OPP_ROOK) | queens))
         | (KMAGICS::get_b_attacks(king, occupied) & (get_bitboard(Color::OPP_BISHOP) | queens));
}

template<class Color>
U64 Board::get_checks() {
    const Square king = lsb(get_bitboard(Color::KING));
    return non_slider_checks<Color>(king) | slider_attackers<Color>(king, get_occ());
}

template<class Color>
Board::KingSafety Board::king_safety() {
    const U64 king = get_bitboard(Color::KING);
    const Square sq = lsb(king);
    U64 checkers = non_slider_checks<Color>(sq);
    U64 pins = 0;

    // Look through friendly pieces to the first enemy on each ray.
    // No intervening piece means check, exactly one means an absolute pin.
    U64 sliders = slider_attackers<Color>(sq, get_bitboard(Color::OPP_ALL));
    while (sliders) {
        const Square from = pop_lsb(sliders);
        const U64 blockers = MAPPED_MOVES::BITS_BETWEEN[sq][from] & get_bitboard(Color::ALL);
        if (!blockers) checkers |= 1ULL << from;
        else if (std::has_single_bit(blockers)) pins |= blockers;
    }
    return {checkers, checkers ? ~0ULL : king | pins};
}

template<class Color>
U64 Board::get_check_blocks(U64 checks) {
    Square king = lsb(this->get_bitboard(Color::KING));
    Square check = lsb(checks);
    return MAPPED_MOVES::BITS_BETWEEN[king][check] | (1ULL << check);
}

template<class Color>
U64 Board::get_opp_attacks() {
    U64 attacks = 0ULL;
    // for (int pc = (int)Color::OPP_PAWN; pc <= (int)Color::OPP_QUEEN; pc++) {
    //     while (from_sqs) {
    //         Square from_sq = pop_lsb(from_sqs);
    //         if constexpr (std::is_same<Color, White>::value)
    //             attacks |= this->gen_piece_attacks<Black, (Piece)pc>(from_sq);
    //         else
    //             attacks |= this->gen_piece_attacks<White, (Piece)pc>(from_sq);
    //     }
    // }
    return attacks;
}
