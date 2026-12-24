template<class Color>
I16 Search::quiesce(
    Board& b,
    Context& ctx,
    I16 alpha,
    I16 beta
) {
    constexpr bool turn = std::is_same<Color, White>::value;
    counters.quiesce_nodes++;

    if (stop_search || b.draw_history().is_draw()) return 0;

    MoveList ml;
    if (b.get_checks<Color>()) {
        // A king move or interposition can be the only way out of check.
        MoveOrdering::generate<Color, GenType::PSEUDOS>(killers, b, ml, ctx);
    } else {
        const I16 eval = (turn ? 1 : -1) * (Evaluate::pestos(b) + 10);
        if (eval >= beta) return beta;
        alpha = std::max(alpha, eval);
        MoveOrdering::generate<Color, GenType::CAPTURES>(killers, b, ml, ctx);
    }

    for (int i = 0; i < ml.size(); i++) {
        // do move
        Move& move = ml[i];
        Context new_ctx = b.do_move<Color>(move, ctx);

        // filter out illegal moves
        if (b.get_checks<Color>()) {
            b.undo_move<Color>(move);
            continue;
        }

        // evaluate after move
        I16 local_eval = turn ? -quiesce<Black>(b, new_ctx, -beta, -alpha)
                              : -quiesce<White>(b, new_ctx, -beta, -alpha);

        // undo move
        b.undo_move<Color>(move);

        // use new evaluation
        if (local_eval >= beta) return beta;
        alpha = std::max(alpha, local_eval);
    }

    return alpha;
}
