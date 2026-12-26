#include "uci.hpp"

#include "engine.hpp"

#include <algorithm>
#include <charconv>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <thread>
#include <utility>
#include <sstream>
#include <string>

namespace {
std::mutex output;

void report_iteration(U16 depth, MoveScore result) {
    std::lock_guard guard(output);
    std::cout << "info depth " << depth << " score ";
    if (Mate::is_mate(result.score)) std::cout << "mate " << Mate::moves(result.score);
    else std::cout << "cp " << result.score;
    if (result.move.get_raw()) std::cout << " pv " << result.move.to_string();
    std::cout << std::endl;
}

void report_best_move(Move best_move) {
    std::lock_guard guard(output);
    std::cout << "bestmove " << (best_move.get_raw() ? best_move.to_string() : "0000") << std::endl;
}
} // namespace

void uci::run(const Parameters& params) {
    Engine engine(params);
    std::jthread worker;

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream ss(line);
        std::string s;
        if (!(ss >> s)) continue;

        if (s.compare("uci") == 0) {
            std::lock_guard guard(output);
            std::cout << "id name ACE - A Chess Engine\n";
            std::cout << "id author " << "Arnav" << "\n";
            std::cout << "uciok\n";
            continue;
        }
        if (s.compare("debug") == 0) {
            continue; // NOT HANDLED/IGNOREABLE
        }
        if (s.compare("isready") == 0) {
            std::lock_guard guard(output);
            std::cout << "readyok" << std::endl;
            continue;
        }
        if (s.compare("setoption") == 0) {
            continue; // NOT HANDLED
        }
        if (s.compare("register") == 0) {
            continue; // NOT HANDLED
        }
        // Only the search thread accesses the engine until it has joined.
        if (s == "stop" || s == "quit" || s == "position" || s == "ucinewgame" ||
            s == "go" || s == "print") {
            if (worker.joinable()) {
                worker.request_stop();
                worker.join();
            }
        }
        if (s == "stop") continue;
        if (s == "quit") return;
        if (s.compare("ucinewgame") == 0) {
            engine.set_position("startpos");
            continue;
        }
        if (s == "position") {
            std::string pos, token;
            ss >> pos;
            if (pos == "fen") {
                pos.clear();
                while (ss >> token && token != "moves") {
                    if (!pos.empty()) pos += ' ';
                    pos += token;
                }
            } else if (pos != "startpos" || (ss >> token && token != "moves")) {
                pos.clear();
            }
            Engine next(params);
            if (!next.set_position(pos)) {
                std::cout << "info string invalid position\n";
                continue;
            }
            bool valid = true;
            std::string move;
            while (ss >> move) {
                if (!next.play(move)) {
                    std::cout << "info string invalid move " << move << '\n';
                    valid = false;
                    break;
                }
            }
            if (valid) engine = std::move(next);
            continue;
        }
        if (s.compare("go") == 0) {

            I64 wtime = -1, winc = 0, btime = -1, binc = 0;
            int movestogo = params.moves_to_go;
            int depth = MAX_DEPTH;
            int mate = 0;
            I64 movetime = -1;
            SearchLimits limits;
            bool is_infinite = false;

            auto read_limit = [&](auto& value) {
                std::string token;
                if (!(ss >> token) || token.front() == '-') return false;
                const auto end = token.data() + token.size();
                const auto [ptr, ec] = std::from_chars(token.data(), end, value);
                return ec == std::errc{} && ptr == end;
            };
            bool valid = true;
            std::string cmd;
            while (valid && ss >> cmd) {
                if (cmd == "searchmoves") limits.root_moves.emplace();
                else if (cmd == "wtime") valid = read_limit(wtime);
                else if (cmd == "btime") valid = read_limit(btime);
                else if (cmd == "winc") valid = read_limit(winc);
                else if (cmd == "binc") valid = read_limit(binc);
                else if (cmd == "movestogo") valid = read_limit(movestogo) && movestogo > 0;
                else if (cmd == "depth") valid = read_limit(depth) && depth > 0;
                else if (cmd == "nodes") valid = read_limit(limits.nodes);
                else if (cmd == "mate") valid = read_limit(mate) && mate > 0;
                else if (cmd == "movetime") valid = read_limit(movetime);
                else if (cmd == "infinite") is_infinite = true;
                else if (limits.root_moves) limits.root_moves->push_back(cmd);
            }
            if (!valid) {
                std::cout << "info string invalid go limit " << cmd << '\n';
                report_best_move({});
                continue;
            }

            const auto time = engine.white_to_move() ? wtime : btime;
            const auto increment = engine.white_to_move() ? winc : binc;
            // The side to move plays its Nth move at ply 2*N - 1.
            if (mate > 0 && mate <= MAX_DEPTH / 2) depth = std::min(depth, 2 * mate - 1);
            limits.mate_search = mate > 0;
            limits.depth = std::clamp(depth, 1, MAX_DEPTH);
            if (!is_infinite) {
                if (movetime >= 0) limits.seconds = movetime / 1000.0;
                else if (time >= 0) {
                    limits.seconds = params.budget(time / 1000.0, increment / 1000.0, movestogo);
                }
            }
            worker = std::jthread([&engine, limits, is_infinite](std::stop_token stop) mutable {
                limits.stop = stop;
                const auto best = engine.search(limits, report_iteration);
                if (is_infinite && !stop.stop_requested()) {
                    // Even a forced mate must wait for "stop" in infinite mode.
                    std::mutex mutex;
                    std::unique_lock lock(mutex);
                    std::condition_variable_any done;
                    done.wait(lock, stop, [] { return false; });
                }
                // Include the interrupted iteration when verifying a node budget.
                if (limits.nodes != std::numeric_limits<U64>::max()) {
                    std::lock_guard guard(output);
                    std::cout << "info nodes " << engine.nodes_searched() << std::endl;
                }
                report_best_move(best.move);
            });
            continue;
        }
        if (s == "print") {
            std::string type;
            ss >> type;
            if (type == "board") engine.board().print();
            if (type == "turn") std::cout << engine.white_to_move() << '\n';
            if (type == "ctx") engine.context().print();
            if (type == "movelist") engine.moves().print();
            if (type == "drawtable") engine.board().draw_history().print();
        }
    }
}
