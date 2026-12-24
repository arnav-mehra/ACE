template<class Color>
MoveScore Search::run(
    Board& b,
    Context& ctx,
    U16 depth,
    double time_left,
    double increment,
    const SearchReport& report
) {
    depth = std::clamp<U16>(depth, 1, MAX_DEPTH);

    // estimate time to move.

    auto start_time = std::chrono::system_clock::now();
    constexpr double EXP_LATENCY = 0.1;
    constexpr double INC_USAGE = 0.8;
    constexpr double MOVE_OVERHEAD = 20.0;
    double target_time = (time_left / MOVE_OVERHEAD) + increment * INC_USAGE - EXP_LATENCY;
    auto end_time = start_time + std::chrono::duration<double>(target_time);

    // initial search.

    stop_search = false;
    MoveScore best = nega_max<Color>(b, ctx, 1, -SCORE_INF, SCORE_INF, 0);

    if (report) report(1, best);

    // iterative deepening.

    constexpr I16 INIT_ASPIRATION = 300;
    bool full_window = false;

    for (int d = 2; d <= depth;) {
        // A mate discovered in quiescence can extend beyond the completed
        // depth. Keep looking for a shorter line until that distance is covered.
        if (Mate::is_mate(best.score) && Mate::plies(best.score) < d) break;

        // Short circuit time: if already used 2/3 of time, can't afford next depth, just return current best to save time.

        auto curr_time = std::chrono::system_clock::now();
        std::chrono::duration<double> used_time = curr_time - start_time;
        if (used_time.count() >= target_time * 0.67) break;

        // A newly discovered mate can be far outside the previous score.
        // Retry once with the full range, keeping the last completed result.
        const int margin = d == 2 ? INIT_ASPIRATION : INIT_ASPIRATION / d;
        const int alpha = full_window ? -SCORE_INF : std::max(-SCORE_INF, best.score - margin);
        const int beta = full_window ? SCORE_INF : std::min(SCORE_INF, best.score + margin);

        stop_search = false;
        std::future<MoveScore> fut = std::async(
            std::launch::async,
            &Search::nega_max<Color>,
            this,
            std::ref(b),
            std::ref(ctx),
            d,
            alpha,
            beta,
            0,
            best.move  // Root only, including retries of the same depth.
        );
        std::future_status status = fut.wait_until(end_time);

        // Get status of thread after wait_until.

        switch (status) {
            case std::future_status::timeout: {
                stop_search = true;
                return best;
            }
            case std::future_status::deferred:
            case std::future_status::ready: {
                MoveScore new_best = fut.get();

                if (!full_window && (new_best.score <= alpha || new_best.score >= beta)) {
                    full_window = true;
                    continue;
                }

                ++d;
                full_window = false;
                best = new_best;
            }
        }

        if (report) report(d - 1, best);
    }

    return best;
}
