#include "uci.hpp"

#include "init.hpp"
#include "search/search_impl.hpp"

#include <iostream>
#include <sstream>
#include <string>

namespace {
void play_moves(
    std::string moves,
    Board& b,
    Context& ctx,
    bool& turn
) {
    while (true) {
        size_t i = moves.find(' ');
        std::string s = moves.substr(
            0, i == std::string::npos ? moves.size() : i
        );

        MoveList ml = MoveList();
        if (turn) b.gen_order_moves<White, GenType::PSEUDOS>(ml, ctx);
             else b.gen_order_moves<Black, GenType::PSEUDOS>(ml, ctx);

        U8 from = string_to_square_num(s[0], s[1]);
        U8 to   = string_to_square_num(s[2], s[3]);

        Move move;
        for (int i = 0; i < ml.size(); i++) {
            if (ml[i].get_from() == from && ml[i].get_to() == to) {
                if (s.size() == 5) { // if promo
                    if (ml[i].get_flag() == char_to_promo_flag(s[4])) {
                        move = ml[i];
                        break;
                    }
                } else { // if not promo
                    move = ml[i];
                    break;
                }
            }
        }
        if (move.get_raw() == 0) {
            std::cout << "invalid move: " << s << " - " << (int)from << ' ' << (int)to << '\n';
            ml.print();
            exit(1);
        }

        if (turn) ctx = b.do_move<White>(move, ctx);
             else ctx = b.do_move<Black>(move, ctx);
        turn = !turn;
        b.assert_board_consistency();

        if (i == std::string::npos) break;
        moves = moves.substr(i + 1);
    }
}

void play_best_move(
    Board& b,
    Context& ctx,
    bool& turn,
    Move& best_move
) {
    std::cout << "bestmove " << best_move.to_string() << "\n";
    if (turn) ctx = b.do_move<White>(best_move, ctx);
         else ctx = b.do_move<Black>(best_move, ctx);
    turn = !turn;
}

} // namespace

void uci::run() {
    init();
    Board b;
    bool turn = true;
    Context ctx = b.from_fen("startpos", turn);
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
            Search::clear_tables();
            ctx = b.from_fen("startpos", turn);
            continue; // NOT HANDLED/IGNOREABLE
        }
        if (s.compare("position") == 0) {
            Search::clear_tables();
            std::string pos; std::cin >> pos;
            std::string ln; std::getline(std::cin, ln);
            size_t i = ln.find("moves");

            if (pos.compare("startpos") == 0) {
                ctx = b.from_fen(pos, turn);
            }
            else if (pos.compare("fen") == 0) {
                std::string fen = ln;
                if (i != std::string::npos) {
                    fen = ln.substr(0, i - 1);
                }
                ctx = b.from_fen(fen, turn);
            }
            else {
                std::cout << "invalid position arg";
                exit(1);
            }

            if (i != std::string::npos) {
                std::string moves = ln.substr(i + 6);
                play_moves(moves, b, ctx, turn);
            }
            continue;
        }
        if (s.compare("go") == 0) {
            std::string ln; std::getline(std::cin, ln); // eat args
            std::stringstream ss(ln);

            int wtime = 900000, winc = 0, btime = 900000, binc = 0;
            int movestogo = 50;
            int depth = MAX_DEPTH;
            int nodes, mate, movetime; // don't care about these
            bool is_infinite = false;

            while (ss.rdbuf()->in_avail() >= 4) {
                std::string cmd; ss >> cmd;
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

            auto [ move, score ] = turn ? Search::search<White>(b, ctx, depth, wtime / 1000.0, winc / 1000.0)
                                        : Search::search<Black>(b, ctx, depth, btime / 1000.0, binc / 1000.0);
            best_move = move;
            if (!is_infinite) play_best_move(b, ctx, turn, move);
        }
        if (s.compare("stop") == 0) {
            play_best_move(b, ctx, turn, best_move);
            continue;
        }
        if (s.compare("ponderhit") == 0) {
            continue; // NOT HANDLED
        }
        if (s.compare("quit") == 0) {
            return;
        }
        if (s.compare("print") == 0) {
            std::string type; std::cin >> type;
            if (type.compare("board") == 0) {
                b.print();
            }
            if (type.compare("turn") == 0) {
                std::cout << turn << '\n';
            }
            if (type.compare("ctx") == 0) {
                ctx.print();
            }
            if (type.compare("movelist") == 0) {
                MoveList ml;
                if (turn) b.gen_order_moves<White, GenType::PSEUDOS>(ml, ctx);
                     else b.gen_order_moves<Black, GenType::PSEUDOS>(ml, ctx);

                ml.print();
            }
            if (type.compare("drawtable") == 0) {
                DrawTable::print();
            }
            continue;
        }
    }
}
