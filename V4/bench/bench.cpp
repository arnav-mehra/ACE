#include "position/board.hpp"
#include "init.hpp"
#include "eval/evaluate.hpp"
#include "search/search.hpp"

#include "timer.hpp"

#include <iostream>
#include <chrono>
#include <map>
#include <fstream>
#include <cmath>

using namespace std;

static Board b;
U16 depth = 9;

int main(int argc, char** argv) {
    init();
    Search search;

    bool turn = true;
    Context ctx = b.from_fen("8/4r3/p3r3/P2bBkp1/1P6/2P3Pp/4R2P/4R1K1 w - - 7 49", turn);

    auto [ move, score ] = search.run<White>(b, ctx, 10);
    std::cout << "info string: " << score << "\n";
    time_fn([&]() {
        

        string testing_fen[] = {
            "startpos",
            "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
            "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
            "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
            "r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1",
            "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
            "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"
        };

        for (string& fen : testing_fen) {
            bool turn;
            search.clear_tables();
            Context ctx = b.from_fen(fen, turn);
            if (turn) search.run<White>(b, ctx, depth);
                 else search.run<Black>(b, ctx, depth);
            // if (turn) Perft::run<White>(b, ctx, depth);
            //      else Perft::run<Black>(b, ctx, depth);
        }
    });

    U64 num = 0, den = 0;
    const auto stats = search.stats();
    for (int i = 0; i <= depth; i++) {
        if (i != depth) num += stats.node_depth_hist[i];
        if (i != 0) den += stats.node_depth_hist[i];
    }
    std::cout << "\nnodes:\t" << (stats.negamax_nodes + stats.quiesce_nodes)
              << "\nbf:\t" << (num + 0.0) / (den + 0.0)
              << "\n";

    std::cout << "\nNull Move Searches:\t" << stats.null_searches
              << "\nNull Move Hits:\t" << stats.null_cutoffs
              << "\n";

    std::cout << "\nkiller hits:\t"   << stats.killer_hits
              << "\nkiller misses:\t" << stats.killer_misses
              << "\nkiller hitrate:\t"  << (stats.killer_hits + 0.0) / (stats.killer_hits + stats.killer_misses + 0.0)
              << "\n";

    std::cout << "\ntt hits:\t"     << stats.tt_hits
              << "\ntt misses:\t"   << stats.tt_misses
              << "\ntt hitrate:\t"   << (stats.tt_hits + 0.0) / (stats.tt_hits + stats.tt_misses + 0.0);
}
