template<class Color>
MoveScore Search::nega_max(
    Board& b,
    Context& ctx,
    U16 depth,
    I16 alpha,
    I16 beta,
    int ply,
    Move priority_move,
    RootMoveOrder* root_order
) {
    constexpr bool turn = std::is_same<Color, White>::value;
    if (should_stop()) {
        return { Move(), 0 };
    }

    counters.node_depth_hist[depth]++;
    counters.negamax_nodes++;

    const auto draw = depth ? b.draw_history().status() : DrawHistory::Status::None;
    if (depth > 0 && (b.dead_position(ctx) || draw == DrawHistory::Status::Automatic)) {
        // UCI still needs a legal move when the root is scored as a draw.
        const bool checked = b.get_checks<Color>() != 0;
        Move move;
        if (ply == 0) move = fallback;
        else if (checked) move = b.first_legal_move<Color>(ctx);
        if (checked && !move.get_raw()) return { Move(), Mate::mated_at(ply) };
        return { draw == DrawHistory::Status::Automatic ? Move{} : move, 0 };
    }

    // Quiescence: at nega_max leaf.

    if (depth == 0) {
        I16 score = quiesce<Color>(b, ctx, alpha, beta, ply);
        return { Move(), score };
    }

    // The root uses the previous iteration's best move. A synthetic pass
    // has no matching game history, so keep its whole subtree out of the TT.
    const bool cacheable = ply > 0 && !in_null_search;
    const I16 original_alpha = alpha;
    const U64 history = cacheable ? b.draw_history().prior_hash() : 0;
    if (cacheable) {
        const auto hit = tt.probe(ctx.hash, history, depth, ply, alpha, beta);
        if (hit.cutoff) return {hit.move, *hit.cutoff};
        priority_move = hit.move;
    }

    const auto safety = b.king_safety<Color>();

    // Null-Move Heuristic

    if (params.null_move && !mate_search && depth >= params.null_min_depth &&
        (params.null_nested || !in_null_search) && !Mate::is_mate(beta)) {
        I16 static_eval = (turn ? 1 : -1) * evaluate_node(b, ctx, turn);

        bool has_piece_req = (
            b.get_bitboard(Color::ALL) != (
                b.get_bitboard(Color::PAWN)
                | b.get_bitboard(Color::KING)
            )
        );
        bool has_static_req = static_eval > beta + params.null_margin;

        if (has_piece_req && !safety.checkers && has_static_req) {
            int bound = (int)beta - (in_null_search ? params.null_nested_offset : 0);
            I16 b1 = (I16)std::clamp(-bound, -SCORE_INF, SCORE_INF);
            I16 b2 = (I16)std::clamp(1 - bound, -SCORE_INF, SCORE_INF);

            const bool was_in_null_search = in_null_search;
            in_null_search = true;
            counters.null_searches++;

            Context new_ctx = b.do_null_move(ctx);
            MoveScore null_best = (
                turn ? nega_max<Black>(b, new_ctx, depth - params.null_reduction, b1, b2, ply + 1)
                     : nega_max<White>(b, new_ctx, depth - params.null_reduction, b1, b2, ply + 1)
            );
            null_best.score *= -1;

            b.undo_null_move();
            in_null_search = was_in_null_search;
            if (stop_search) return { Move(), 0 };

            if (null_best.score >= beta) {
                // A pass cannot establish a lower bound in stalemate.
                if (!b.has_legal_move<Color>(ctx, safety)) return { Move(), 0 };
                counters.null_cutoffs++;
                return { Move(), beta }; // eval after not moving
            }
        }
    }

    MoveList ml;
    // With at most two plies left, a child cannot update this side's
    // history or this depth's killers. Deeper searches must score up front.
    const bool shallow = ply > 0 && depth <= 2;
    const bool shallow_tt = shallow && priority_move.get_raw();
    bool generation_pending = shallow_tt && !safety.checkers && b.pseudo_legal_regular<Color>(priority_move);
    std::span<Move> moves;
    bool deferred = false;
    bool quiets_pending = false;
    if (generation_pending) {
        priority_move.set_score(MoveOrdering::MAX_SCORE);
        moves = std::span<Move>(&priority_move, 1);
    } else if (shallow && !priority_move.get_raw() && !safety.checkers &&
               !(b.get_bitboard(Color::PAWN) & Color::PAWN_FINAL_RANK)) {
        // Try one capture before generating quiets only if it must rank first.
        MoveOrdering::generate<Color, GenType::CAPTURES>(params, killers, b, ml, ctx, safety, {}, depth);
        quiets_pending = true;
        if (ml.size()) {
            MoveOrdering::pick_next(ml.view());
            if (MoveOrdering::beats_quiets(params, ml[0])) moves = ml.view().first(1);
        }
    } else {
        b.gen_moves<Color, GenType::PSEUDOS>(ml, ctx, &safety);
        moves = ml.view();
        deferred = shallow_tt && MoveOrdering::take_priority(moves, priority_move);
        if (!deferred) MoveOrdering::score_moves<Color>(params, killers, b, moves, priority_move, depth);
        if (root_order) {
            // The optional root ordering uses the heuristic order to break ties.
            ml.sort();
            root_order->apply(ml, priority_move);
        }
    }

    MoveScore best = { Move(), -SCORE_INF };
    I16 legal_move_count = 0;

    unsigned picked = 0;
    for (auto remaining = moves; ; remaining = remaining.subspan(1)) {
        if (remaining.empty() && quiets_pending) {
            // Either no capture outranked quiets, or the first failed to cut off.
            const auto tried = moves.size();
            MoveOrdering::generate<Color, GenType::QUIETS>(params, killers, b, ml, ctx, safety, {}, depth);
            remaining = ml.view().subspan(tried);
            quiets_pending = false;
        }
        if (remaining.empty()) {
            if (!generation_pending) break;
            generation_pending = false;
            b.gen_moves<Color, GenType::PSEUDOS>(ml, ctx, &safety);
            // The TT move failed to cut off. Skip it only on an exact match.
            remaining = ml.view();
            if (MoveOrdering::take_priority(remaining, priority_move))
                remaining = remaining.subspan(1);
            if (remaining.empty()) break;
            deferred = true;
        }
        if (deferred && remaining.data() != moves.data()) {
            MoveOrdering::score_moves<Color>(params, killers, b, remaining, priority_move, depth);
            deferred = false;
        }
        // A first-move cutoff needs just one scan. Sort the rest once if we continue.
        if (!generation_pending && !deferred && !root_order) {
            if (picked == 0) MoveOrdering::pick_next(remaining);
            else if (picked == 1) MoveList::sort(remaining);
            ++picked;
        }
        Move& move = remaining.front();
        if (ply == 0 && root_moves &&
            std::find(root_moves->begin(), root_moves->end(), move.to_string()) == root_moves->end()) {
            continue;
        }
        Context new_ctx = b.do_generated_move<Color>(move, ctx);

        // filter out illegal moves
        if (safety.needs_check(move) && b.get_checks<Color>()) {
            b.undo_move<Color>(move);
            continue;
        }
        legal_move_count++;

        using Opponent = std::conditional_t<turn, Black, White>;
        auto search_move = [&](U16 child_depth, I16 upper) -> I16 {
            return -nega_max<Opponent>(b, new_ctx, child_depth, -upper, -alpha, ply + 1).score;
        };

        const U64 before = visited;
        const U16 child_depth = depth - 1;
        const bool reduce = params.lmr && child_depth >= params.lmr_reduction &&
                            legal_move_count >= params.lmr_first_move && !mate_search &&
                            !safety.checkers && move.get_capture() == Piece::NA &&
                            move.get_flag() < Flag::KNIGHT_PROMO && !b.get_checks<Opponent>();
        I16 score = 0;
        if (reduce) {
            // A reduced probe can reach quiescence. Never cut off on its score.
            ++counters.lmr_reductions;
            const bool extra = params.lmr_extra_move && legal_move_count >= params.lmr_extra_move &&
                               depth >= params.lmr_extra_depth && child_depth > params.lmr_reduction;
            score = search_move(child_depth - params.lmr_reduction - extra, alpha + 1);
        }
        if (!reduce || (score > alpha && !stop_search)) {
            if (reduce) ++counters.lmr_researches;
            // Verify promising reductions at normal depth, including at
            // zero-window nodes where PVS needs no separate scout.
            const bool scout = params.pvs && depth >= params.pvs_min_depth &&
                               legal_move_count > params.full_window_moves && alpha + 1 < beta;
            score = search_move(child_depth, scout ? alpha + 1 : beta);
            if (scout && score > alpha && score < beta && !stop_search) {
                ++counters.pvs_researches;
                score = search_move(child_depth, beta);
            }
        }

        // The mover can claim before playing the move, independently of
        // whether the opponent would claim in the resulting position.
        if (score < 0 && move.get_reversable() && b.draw_history().is_draw()) score = 0;
        b.undo_move<Color>(move);
        if (stop_search) return { Move(), 0 };
        if (root_order) root_order->record(move, visited - before);

        if (legal_move_count == 1 || score > best.score) {
            best = { move, score };
        }
        alpha = std::max(alpha, best.score);
        if (alpha >= beta) {
            killers.add_move(turn, move, depth, params);
            break;
        }
    }

    // Checkmate or Stalemate.

    if (legal_move_count == 0) {
        I16 score = safety.checkers ? Mate::mated_at(ply) : 0;
        return { Move(), score };
    }

    // A claim guarantees zero but the player may prefer to play on.
    if (draw == DrawHistory::Status::Claimable && best.score < 0) best.score = 0;
    if (cacheable && !stop_search) {
        tt.store(ctx.hash, history, depth, ply, original_alpha, beta, best);
    }
    return best;
}
