template<class Color>
I16 Search::quiesce(
    Board& b,
    Context& ctx,
    I16 alpha,
    I16 beta,
    int ply
) {
    constexpr bool turn = std::is_same<Color, White>::value;
    if (should_stop()) return 0;
    counters.quiesce_nodes++;

    const auto safety = b.king_safety<Color>();
    const bool in_check = safety.in_check;
    const auto status = b.draw_history().status();
    const bool draw = b.dead_position(ctx) || status == DrawHistory::Status::Automatic;
    if (status == DrawHistory::Status::Claimable ||
        (!draw && alpha < 0 && b.can_claim_by_move<Color>(ctx))) {
        if (beta <= 0) {
            if (in_check && !b.has_legal_move<Color>(ctx, safety)) return Mate::mated_at(ply);
            return 0;
        }
        alpha = std::max<I16>(alpha, 0);
    }
    bool found_evasion = false;

    MoveList ml;
    if (in_check) {
        // A king move or interposition can be the only way out of check.
        MoveOrdering::generate<Color, GenType::PSEUDOS>(params, killers, b, ml, ctx, safety);
    } else {
        // Stalemate is a draw even if the static score would cut off.
        if (draw || !b.has_legal_move<Color>(ctx, safety)) return 0;
        const I16 eval = (turn ? 1 : -1) * evaluate_node(b, ctx, turn);
        if (eval >= beta) return beta;
        alpha = std::max(alpha, eval);
        MoveOrdering::generate<Color, GenType::TACTICAL>(params, killers, b, ml, ctx, safety);
    }

    for (auto remaining = ml.view(); !remaining.empty(); remaining = remaining.subspan(1)) {
        MoveOrdering::pick_next(remaining);
        Move& move = remaining.front();
        Context new_ctx = b.do_generated_move<Color>(move, ctx);

        // filter out illegal moves
        if (safety.needs_check(move) && b.get_checks<Color>()) {
            b.undo_move<Color>(move);
            continue;
        }

        if (params.qsee && !in_check && !mate_search && SEE::prune<Color>(b, move)) {
            ++counters.qsee_prunes;
            b.undo_move<Color>(move);
            continue;
        }

        found_evasion = true;
        if (draw) {
            b.undo_move<Color>(move);
            return 0;
        }

        // evaluate after move
        I16 local_eval = turn ? -quiesce<Black>(b, new_ctx, -beta, -alpha, ply + 1)
                              : -quiesce<White>(b, new_ctx, -beta, -alpha, ply + 1);

        // undo move
        b.undo_move<Color>(move);

        if (stop_search) return 0;

        // use new evaluation
        if (local_eval >= beta) return beta;
        alpha = std::max(alpha, local_eval);
    }

    if (in_check && !found_evasion) return Mate::mated_at(ply);
    return alpha;
}
