#include "engine.hpp"
#include "init.hpp"

Engine::Engine() {
    init();
    set_position("startpos");
}

void Engine::set_position(const std::string& fen) {
    ctx = position.from_fen(fen, white);
    searcher.clear_tables();
}

MoveList Engine::moves() {
    MoveList list;
    if (white) position.gen_moves<White, GenType::PSEUDOS>(list, ctx);
    else position.gen_moves<Black, GenType::PSEUDOS>(list, ctx);
    return list;
}

bool Engine::play(std::string_view notation) {
    auto list = moves();
    for (int i = 0; i < list.size(); ++i) {
        Move& move = list[i];
        if (move.to_string() != notation) continue;

        auto next = white ? position.do_move<White>(move, ctx)
                          : position.do_move<Black>(move, ctx);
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
    return white ? searcher.run<White>(position, ctx, depth, time_left, increment, report)
                 : searcher.run<Black>(position, ctx, depth, time_left, increment, report);
}
