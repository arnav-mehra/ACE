#include "init.hpp"
#include "search/search.hpp"
#include <cstdlib>
#include <iostream>

namespace {
void check(bool ok, const char* description) {
    if (!ok) {
        std::cerr << description << '\n';
        std::exit(1);
    }
}

template<class Color>
void check_tt_moves(const char* fen) {
    Board board;
    bool white;
    auto ctx = board.from_fen(fen, white);
    MoveList moves;
    board.gen_moves<Color, GenType::PSEUDOS>(moves, ctx);
    bool expected[64][64] = {};
    for (Move move : moves.view()) {
        const bool regular = move.get_flag() == Flag::REGULAR;
        check(board.pseudo_legal_regular<Color>(move) == regular, fen);
        if (regular) expected[move.get_from()][move.get_to()] = true;
    }
    // Include blocked moves and stale metadata from an unrelated entry.
    for (Square from = 0; from < 64; ++from) {
        for (Square to = 0; to < 64; ++to) {
            Move move(from, to, Flag::REGULAR);
            const auto capture = board.get_board(to);
            const bool reversible = capture == Piece::NA && board.get_board(from) != Piece(Color::PAWN);
            move.set_metadata(capture, reversible);
            check(board.pseudo_legal_regular<Color>(move) == expected[from][to], fen);
            move.set_metadata(capture, !reversible);
            check(!board.pseudo_legal_regular<Color>(move), "Stale TT reversibility");
            move.set_metadata(capture == Piece::NA ? Piece(Color::OPP_PAWN) : Piece::NA, reversible);
            check(!board.pseudo_legal_regular<Color>(move), "Stale TT capture");
        }
    }
}

void compare_search(const char* fen) {
    Board board;
    bool white;
    auto ctx = board.from_fen(fen, white);
    auto run = [&](Search& search) {
        return white ? search.run<White>(board, ctx, 4)
                     : search.run<Black>(board, ctx, 4);
    };
    // TT move ordering can change which moves LMR reduces. Compare
    // scores at the same full depth, then check reuse with defaults.
    Parameters params;
    params.lmr = 0;
    Search on(params);
    params.tt = 0;
    Search off(params);
    auto expected = run(off);
    auto actual = run(on);
    check(!off.stats().tt_hits && !off.stats().tt_misses, "Disabled search used the table");
    check(on.stats().tt_hits && on.stats().tt_cutoffs, "Search never reused a cached score");
    check(actual.score == expected.score && actual.move.get_masked() == expected.move.get_masked(),
          fen);

    Search defaults;
    run(defaults);
    const auto cutoffs = defaults.stats().tt_cutoffs;
    run(defaults);
    check(defaults.stats().tt_cutoffs > cutoffs, "Default search failed to reuse cached scores");
}
}

int main() {
    TranspositionTable tt;
    Move first(62, 47, Flag::REGULAR);
    Move better(62, 45, Flag::REGULAR);
    auto probe = [&](U64 key, I16 alpha, I16 beta) {
        return tt.probe(key, 0, 4, 0, alpha, beta);
    };

    // V3 treated a fail-high from a narrow window as an exact result.
    tt.store(0, 0, 4, 0, -101, -100, {first, 3});
    check(probe(0, -10, 3).cutoff == 3, "Lower bound must cut at beta");
    auto wider = probe(0, -100, 100);
    check(!wider.cutoff && wider.move.get_masked() == first.get_masked(),
          "Lower bound must leave a wider window open");
    tt.store(0, 0, 4, 0, -100, 100, {better, 36});
    check(probe(0, -100, 100).cutoff == 36, "Full search must replace the lower bound");
    check(!tt.probe(0, 0, 5, 0, -100, 100).cutoff, "Shallow score reused");
    check(!tt.probe(0, 1, 4, 0, -100, 100).cutoff, "Score crossed draw histories");

    tt.store(1, 0, 4, 0, 20, 21, {first, 20});
    check(probe(1, 20, 30).cutoff == 20, "Upper bound must cut at alpha");
    check(!probe(1, 0, 30).cutoff, "Upper bound must leave a wider window open");

    for (int sign : {-1, 1}) {
        tt.store(2, 0, 5, 6, -32767, 32767, {first, I16(sign * (Mate::value - 9))});
        check(tt.probe(2, 0, 4, 2, -32767, 32767).cutoff == sign * (Mate::value - 5),
              "Mate distance changed across roots");
    }

    const U64 stride = TranspositionTable::bucket_count;
    check(!probe(stride, -100, 100).cutoff, "Index collision mistaken for a hit");
    tt.store(stride, 0, 1, 0, -100, 100, {first, 1});
    tt.store(2 * stride, 0, 2, 0, -100, 100, {first, 2});
    check(probe(0, -100, 100).cutoff == 36, "Collision evicted the deeper result");
    tt.clear_cells();
    check(!probe(0, -100, 100).cutoff, "Clear retained a zero-key entry");

    TranspositionTable disabled(false);
    disabled.store(1, 0, 4, 0, -100, 100, {first, 5});
    check(!disabled.probe(1, 0, 4, 0, -100, 100).cutoff, "Disabled table reused a score");

    init();
    check_tt_moves<White>("startpos");
    check_tt_moves<White>("r3k2r/8/8/3pP3/8/8/8/R3K2R w KQkq d6 0 2");
    check_tt_moves<Black>("4k3/8/8/8/3pP3/8/1p6/R3K3 b - e3 0 2");
    compare_search("startpos");
    compare_search("rnb1kbnr/5ppp/p1p5/1pPpp1q1/1P4P1/7P/PQ1PPP2/RNB1KBNR b KQkq - 1 7");
    compare_search("rnbqkbnr/pp1p4/5p1p/2p3p1/2P1p3/Q2P2PB/PP2PP1P/RNBK2NR b kq - 1 7");
    compare_search("r2q1bnr/p2np1p1/3p2k1/6Pp/PPp5/2R2P2/2PPK2P/1NB1Q1NR w - - 2 18");
}
