#include "uci.hpp"

#include "engine.hpp"

#include <algorithm>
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

void uci::run() {
    Engine engine;
    std::jthread worker;

    std::string s;
    while (std::cin >> s) {

        if (s.compare("uci") == 0) {
            std::lock_guard guard(output);
            std::cout << "id name " << "MyChess" << "\n";
            std::cout << "id author " << "Arnav" << "\n";
            std::cout << "uciok\n";
            continue;
        }
        if (s.compare("debug") == 0) {
            std::string ln; std::getline(std::cin, ln); // eat args
            continue; // NOT HANDLED/IGNOREABLE
        }
        if (s.compare("isready") == 0) {
            std::lock_guard guard(output);
            std::cout << "readyok" << std::endl;
            continue;
        }
        if (s.compare("setoption") == 0) {
            std::string ln; std::getline(std::cin, ln); // eat args
            continue; // NOT HANDLED
        }
        if (s.compare("register") == 0) {
            std::string ln; std::getline(std::cin, ln); // eat args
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
            std::string pos;
            std::cin >> pos;
            std::string line;
            std::getline(std::cin, line);
            const auto i = line.find("moves");
            if (pos == "fen") pos = line.substr(0, i);
            else if (pos != "startpos") pos.clear();
            Engine next;
            if (!next.set_position(pos)) {
                std::cout << "info string invalid position\n";
                continue;
            }
            bool valid = true;
            if (i != std::string::npos) {
                std::istringstream moves(line.substr(i + 5));
                std::string move;
                while (moves >> move) {
                    if (!next.play(move)) {
                        valid = false;
                        std::cout << "info string invalid move " << move << '\n';
                        break;
                    }
                }
            }
            if (valid) engine = std::move(next);
            continue;
        }
        if (s.compare("go") == 0) {
            std::string ln; std::getline(std::cin, ln); // eat args
            std::stringstream ss(ln);

            int wtime = -1, winc = 0, btime = -1, binc = 0;
            int movestogo = 20;
            int depth = MAX_DEPTH;
            int mate = 0, movetime = -1;
            SearchLimits limits;
            bool is_infinite = false;

            std::string cmd;
            while (ss >> cmd) {
                if (cmd == "searchmoves") limits.root_moves.emplace();
                else if (cmd.compare("wtime")     == 0) ss >> wtime;
                else if (cmd.compare("btime")     == 0) ss >> btime;
                else if (cmd.compare("winc")      == 0) ss >> winc;
                else if (cmd.compare("binc")      == 0) ss >> binc;
                else if (cmd.compare("movestogo") == 0) ss >> movestogo;
                else if (cmd.compare("depth")     == 0) ss >> depth;
                else if (cmd.compare("nodes")     == 0) ss >> limits.nodes;
                else if (cmd.compare("mate")      == 0) ss >> mate;
                else if (cmd.compare("movetime")  == 0) ss >> movetime;
                else if (cmd.compare("infinite")  == 0) is_infinite = true;
                else if (limits.root_moves) limits.root_moves->push_back(cmd);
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
                    limits.seconds = SearchLimits::clock_budget(time / 1000.0, increment / 1000.0, movestogo);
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
                report_best_move(best.move);
            });
            continue;
        }
        if (s == "print") {
            std::string type;
            std::cin >> type;
            if (type == "board") engine.board().print();
            if (type == "turn") std::cout << engine.white_to_move() << '\n';
            if (type == "ctx") engine.context().print();
            if (type == "movelist") engine.moves().print();
            if (type == "drawtable") engine.board().draw_history().print();
        }
    }
}
