#include "engine.hpp"
#include "init.hpp"

#include <stdexcept>
#include <utility>

Engine::Engine(const Parameters& settings) : searcher(settings) {
    init();
    set_position("startpos");
}

bool Engine::set_position(const std::string& fen) {
    Board next;
    bool next_white;
    try {
        ctx = next.from_fen(fen, next_white);
    } catch (const std::invalid_argument&) {
        return false;
    }
    position = std::move(next);
    white = next_white;
    searcher.clear_tables();
    return true;
}

MoveList Engine::moves() {
    MoveList list;
    if (white) position.gen_moves<White, GenType::PSEUDOS>(list, ctx);
    else position.gen_moves<Black, GenType::PSEUDOS>(list, ctx);
    return list;
}

bool Engine::play(std::string_view notation) {
    if (position.draw_history().status() == DrawHistory::Status::Automatic) return false;
    auto list = moves();
    for (int i = 0; i < list.size(); ++i) {
        Move& move = list[i];
        if (move.to_string() != notation) continue;

        auto next = white ? position.do_generated_move<White>(move, ctx)
                          : position.do_generated_move<Black>(move, ctx);
        if (white ? position.get_checks<White>() : position.get_checks<Black>()) {
            if (white) position.undo_move<White>(move);
            else position.undo_move<Black>(move);
            return false;
        }
        ctx = next;
        white = !white;
        return true;
    }
    return false;
}

MoveScore Engine::search(U16 depth, double time_left, double increment, const SearchReport& report) {
    return search({depth, parameters().budget(time_left, increment)}, report);
}

MoveScore Engine::search(SearchLimits limits, const SearchReport& report) {
    return white ? searcher.run<White>(position, ctx, limits, report)
                 : searcher.run<Black>(position, ctx, limits, report);
}
