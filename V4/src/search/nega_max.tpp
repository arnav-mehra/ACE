template<class Color>
MoveScore Search::nega_max(
    Board& b,
    Context& ctx,
    U16 depth,
    I16 alpha,
    I16 beta,
    int ply,
    Move priority_move
) {
    constexpr bool turn = std::is_same<Color, White>::value;
    counters.node_depth_hist[depth]++;
    counters.negamax_nodes++;

    if (stop_search) {
        return { Move(), 0 };
    }

    if (depth > 0 && b.draw_history().is_draw()) {
        if (b.get_checks<Color>() && !b.has_legal_move<Color>(ctx)) return { Move(), Mate::mated_at(ply) };
        return { Move(), 0 };
    }

    // Quiescence: at nega_max leaf.

    if (depth == 0) {
        I16 score = quiesce<Color>(b, ctx, alpha, beta, ply);
        return { Move(), score };
    }

    // Null-Move Heuristic

    if (depth >= NULL_DEPTH_REDUCTION && !Mate::is_mate(beta)) {
        U64 no_checks = b.get_checks<Color>() == 0ULL;
        I16 static_eval = (turn ? 1 : -1) * Evaluate::pestos(b);

        bool has_piece_req = (
            b.get_bitboard(Color::ALL) != (
                b.get_bitboard(Color::PAWN)
                | b.get_bitboard(Color::KING)
            )
        );
        bool has_static_req = static_eval > beta;

        if (has_piece_req & no_checks & has_static_req) {
            int bound = (int)beta - (in_null_search ? 20 : 0);
            I16 b1 = (I16)std::clamp(-bound, -SCORE_INF, SCORE_INF);
            I16 b2 = (I16)std::clamp(1 - bound, -SCORE_INF, SCORE_INF);

            in_null_search = true;
            counters.null_searches++;

            Context new_ctx = ctx;
            new_ctx.toggle_hash_turn();
            new_ctx.clear_en_passant();
            MoveScore null_best = (
                turn ? nega_max<Black>(b, new_ctx, depth - NULL_DEPTH_REDUCTION, b1, b2, ply + 1)
                     : nega_max<White>(b, new_ctx, depth - NULL_DEPTH_REDUCTION, b1, b2, ply + 1)
            );
            null_best.score *= -1;

            in_null_search = false;

            if (null_best.score >= beta) {
                counters.null_cutoffs++;
                return { Move(), beta }; // eval after not moving
            }
        }
    }

    // Tests Moves.

    MoveList ml;
    MoveOrdering::generate<Color, GenType::PSEUDOS>(killers, b, ml, ctx, priority_move, depth);

    MoveScore best = { Move(), -SCORE_INF };
    I16 legal_move_count = 0;

    for (int i = 0; i < ml.size(); i++) {
        // do move
        Move& move = ml[i];
        Context new_ctx = b.do_move<Color>(move, ctx);

        // filter out illegal moves
        if (b.get_checks<Color>()) {
            b.undo_move<Color>(move);
            continue;
        }
        legal_move_count++;

        // determine local evaluation
        MoveScore local_best = (
            turn ? nega_max<Black>(b, new_ctx, depth - 1, -beta, -alpha, ply + 1)
                 : nega_max<White>(b, new_ctx, depth - 1, -beta, -alpha, ply + 1)
        );
        local_best.score *= -1;

        // undo move
        b.undo_move<Color>(move);

        // use new evaluation
        if ((best.move.get_raw() == 0) | (local_best.score > best.score)) {
            best = { move, local_best.score };
        }
        alpha = std::max(alpha, best.score);
        if (alpha >= beta) {
            killers.add_move(turn, move, depth);
            break;
        }
    }

    // Checkmate or Stalemate.

    if (legal_move_count == 0) {
        I16 score = b.get_checks<Color>() ? Mate::mated_at(ply) : 0;
        return { Move(), score };
    }

    return best;
}

template<class Color>
MoveScore Search::nega_scout(
    Board& b,
    Context& ctx,
    U16 depth,
    I16 alpha,
    I16 beta,
    int ply
) {
    constexpr bool turn = std::is_same<Color, White>::value;
    I16 og_alpha = alpha;
    I16 og_beta = beta;

    if (depth > 0 && b.draw_history().is_draw()) {
        if (b.get_checks<Color>() && !b.has_legal_move<Color>(ctx)) return { Move(), Mate::mated_at(ply) };
        return { Move(), 0 };
    }

    // TT-lookup: to adjust bounds and get priority move.

    auto [ tt_hit, tt_cell ] = tt.get_cell(ctx.hash, depth);
    if (tt_hit && tt_cell->get_depth() >= depth) {
        switch (tt_cell->node_type) {
            case TranspositionTable::NodeType::EXACT: return { tt_cell->move, tt_cell->score };
            case TranspositionTable::NodeType::LOWER: alpha = std::max(alpha, tt_cell->score);
            case TranspositionTable::NodeType::UPPER: beta  = std::min(beta,  tt_cell->score);
        }
        if (alpha >= beta) return { tt_cell->move, tt_cell->score };
    }
    Move priority_move = tt_hit ? tt_cell->move : Move();

    // Quiescence: at nega_max leaf.

    if (depth == 0) {
        I16 score = quiesce<Color>(b, ctx, alpha, beta, ply);
        return { Move(), score };
    }

    // Tests Moves.

    MoveList ml;
    MoveOrdering::generate<Color, GenType::PSEUDOS>(killers, b, ml, ctx, priority_move, depth);

    MoveScore best = { Move(), -SCORE_INF };
    I16 legal_move_count = 0;

    for (int i = 0; i < ml.size(); i++) {
        // do move
        Move& move = ml[i];
        Context new_ctx = b.do_move<Color>(move, ctx);

        // filter out illegal moves
        if (b.get_checks<Color>()) {
            b.undo_move<Color>(move);
            continue;
        }
        legal_move_count++;

        // determine local evaluation
        MoveScore local_best = (
            turn ? nega_scout<Black>(b, new_ctx, depth - 1, -beta, -og_alpha, ply + 1)
                 : nega_scout<White>(b, new_ctx, depth - 1, -beta, -og_alpha, ply + 1)
        );
        local_best.score *= -1;

        if ((local_best.score > alpha) & (local_best.score < og_beta) & (i > 0)) {
            MoveScore local_best = (
                turn ? nega_scout<Black>(b, new_ctx, depth - 1, -og_beta, -og_alpha, ply + 1)
                    : nega_scout<White>(b, new_ctx, depth - 1, -og_beta, -og_alpha, ply + 1)
            );
            local_best.score *= -1;
        }

        // undo move
        b.undo_move<Color>(move);

        // use new evaluation
        if ((best.move.get_raw() == 0) | (local_best.score > best.score)) {
            best = { move, local_best.score };
        }
        og_alpha = std::max(og_alpha, best.score);
        if (og_alpha >= og_beta) break;
        beta = og_alpha + 1;
    }

    // Checkmate or Stalemate.

    if (legal_move_count == 0) {
        I16 score = b.get_checks<Color>() ? Mate::mated_at(ply) : 0;
        best = { Move(), score };
    }

    // Mate scores are relative to this root. The same position may be
    // reached at a different ply, so only cache position-relative scores.
    if (!Mate::is_mate(best.score)) {
        tt.set_cell(tt_cell, ctx.hash, depth, best, og_alpha, beta);
    }

    return best;
}
