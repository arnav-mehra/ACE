#include "uci.hpp"

#include "engine.hpp"

#include <algorithm>
#include <iostream>
#include <sstream>
#include <string>

namespace {
void report_iteration(U16 depth, MoveScore result) {
    std::cout << "info depth " << depth << " score ";
    if (Mate::is_mate(result.score)) std::cout << "mate " << Mate::moves(result.score);
    else std::cout << "cp " << result.score;
    if (result.move.get_raw()) std::cout << " pv " << result.move.to_string();
    std::cout << '\n';
}

void report_best_move(Move best_move) {
    if (best_move.get_raw() == 0) {
        std::cout << "bestmove 0000\n";
        return;
    }
    std::cout << "bestmove " << best_move.to_string() << "\n";
}
} // namespace

void uci::run() {
    Engine engine;
    Move best_move;

    std::string s;
    while (std::cin >> s) {

        if (s.compare("uci") == 0) {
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
            std::cout << "readyok\n";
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
        if (s.compare("ucinewgame") == 0) {
            engine.set_position("startpos");
            best_move = {};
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
            if (!engine.set_position(pos)) {
                std::cout << "info string invalid position\n";
                continue;
            }
            best_move = {};
            if (i != std::string::npos) {
                std::istringstream moves(line.substr(i + 5));
                std::string move;
                while (moves >> move) {
                    if (!engine.play(move)) {
                        std::cout << "info string invalid move " << move << '\n';
                        break;
                    }
                }
            }
            continue;
        }
        if (s.compare("go") == 0) {
            std::string ln; std::getline(std::cin, ln); // eat args
            std::stringstream ss(ln);

            int wtime = -1, winc = 0, btime = -1, binc = 0;
            int movestogo = 20;
            int depth = MAX_DEPTH;
            int nodes, mate, movetime = -1;
            bool is_infinite = false;

            std::string cmd;
            while (ss >> cmd) {
                if      (cmd.compare("wtime")     == 0) ss >> wtime;
                else if (cmd.compare("btime")     == 0) ss >> btime;
                else if (cmd.compare("winc")      == 0) ss >> winc;
                else if (cmd.compare("binc")      == 0) ss >> binc;
                else if (cmd.compare("movestogo") == 0) ss >> movestogo;
                else if (cmd.compare("depth")     == 0) ss >> depth;
                else if (cmd.compare("nodes")     == 0) ss >> nodes;
                else if (cmd.compare("mate")      == 0) ss >> mate;
                else if (cmd.compare("movetime")  == 0) ss >> movetime;
                else if (cmd.compare("infinite")  == 0) is_infinite = true;
            }

            const auto time = engine.white_to_move() ? wtime : btime;
            const auto increment = engine.white_to_move() ? winc : binc;
            SearchLimits limits;
            limits.depth = std::clamp(depth, 1, MAX_DEPTH);
            if (!is_infinite) {
                if (movetime >= 0) limits.seconds = movetime / 1000.0;
                else if (time >= 0) {
                    limits.seconds = SearchLimits::clock_budget(time / 1000.0, increment / 1000.0, movestogo);
                }
            }
            best_move = engine.search(limits, report_iteration).move;
            if (!is_infinite) report_best_move(best_move);
        }
        if (s == "stop") {
            report_best_move(best_move);
            continue;
        }
        if (s == "quit") return;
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
