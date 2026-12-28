#include "engine.hpp"
#include "eval/pesto.hpp"
#include "init.hpp"

#include <cstdlib>
#include <iostream>

namespace {
int evaluate(const char* fen) {
    Board board;
    bool white;
    board.from_fen(fen, white);
    return Evaluate::pestos(board);
}

void check_pair(const char* fen, const char* mirrored, int expected) {
    const int original = evaluate(fen);
    const int flipped = evaluate(mirrored);
    if (original != expected || flipped != -expected) {
        std::cerr << fen << " expected " << expected << " and " << -expected
                  << " after mirroring, got " << original << " and " << flipped << '\n';
        std::exit(1);
    }
}
}

int main() {
    init();
    // Deliberately collide every cache probe. Distinguish the side to move,
    // castling rights, and different pieces on the same occupied squares.
    Neural::Cache cache;
    for (auto fen : {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -",
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq -",
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b - -",
        "4k3/8/8/8/8/8/8/R2QK3 b - -",
        "4k3/8/8/8/8/8/8/R2NK3 b - -",
        // d5 and d1 share a packed byte. Change each half independently.
        "4k3/8/8/3Q4/8/8/8/R2NK3 b - -",
        "4k3/8/8/3Q4/8/8/8/R2BK3 b - -",
    }) {
        Board board;
        bool turn;
        auto ctx = board.from_fen(fen, turn);
        ctx.hash = 0;
        const auto expected = Neural::evaluate(board, ctx, turn);
        if (cache.evaluate(board, ctx, turn) != expected ||
            cache.evaluate(board, ctx, turn) != expected) {
            std::cerr << "Incorrect neural cache score on " << fen << '\n';
            return 1;
        }
    }

    for (auto predict : {Neural::evaluate_q16, Neural::evaluate447, Neural::evaluate208}) {
        // Force cache misses so consecutive placements exercise the running sums.
        // With E208 the first pair rounded a centipawn apart without the full-score fallback.
        Neural::Cache cache(predict);
        auto compare = [&](const char* fen) {
            Board board;
            bool turn;
            auto ctx = board.from_fen(fen, turn);
            ctx.hash = 0;
            const auto expected = predict(board, ctx, turn);
            if (cache.evaluate(board, ctx, turn) != expected ||
                cache.evaluate(board, ctx, turn) != expected) {
                std::cerr << "Incremental mover score differs on " << fen << '\n';
                std::exit(1);
            }
        };
        compare("3r2k1/p1Rrppb1/1p3npp/4Q3/4p3/BB5P/PP3PP1/4R1K1 b - -");
        compare("3r2k1/p2rppb1/1p3npp/3BQ3/4p3/B6P/PP3PP1/2R1R1K1 b - -");
        compare("startpos");
        // Interleave perspectives across refreshes. Change rights alone, castle,
        // promote, capture en passant, and replace a piece on an occupied square.
        for (int i = 0; i < 12; ++i) {
            compare("r3k2r/8/8/3pP3/8/8/8/R3K2R w KQkq d6");
            compare("r3k2r/8/8/3pP3/8/8/8/R3K2R b KQkq -");
            compare("r3k2r/8/8/3pP3/8/8/8/R3K2R w Qk -");
            compare("r3k2r/8/3P4/8/8/8/8/R3K2R b KQkq -");
            compare("r4rk1/8/3P4/8/8/8/8/R3K2R w KQ -");
            compare("r3k2r/8/8/3pP3/8/8/8/R4RK1 b kq -");
            compare("r4rk1/3P4/8/8/8/8/8/R3K2R w KQ -");
            compare("r2N1rk1/8/8/8/8/8/8/R3K2R b KQ -");
            compare("r2Q1rk1/8/8/8/8/8/8/R3K2R b KQ -");
        }
    }

    // With no pieces besides pawns and kings, use only the endgame tables.
    const auto e1 = string_to_square_num('e', '1');
    const auto h1 = string_to_square_num('h', '1');
    const int king = int(Piece::WHITE_KING);
    int ending = PeSTOs::defaults().eg[king][e1] - PeSTOs::defaults().eg[king][h1];
    for (char file = 'a'; file <= 'h'; ++file) {
        ending += PeSTOs::defaults().eg[int(Piece::WHITE_PAWN)][string_to_square_num(file, '2')];
    }
    check_pair("7k/8/8/8/8/8/PPPPPPPP/4K3 w - - 0 1",
               "4k3/pppppppp/8/8/8/8/8/7K b - - 0 1", ending);

    // The kings cancel. A single piece on b2 (mirrored to b7) determines
    // both the phase and the entire score.
    const auto b2 = string_to_square_num('b', '2');
    auto tapered = [b2](Piece piece, int phase) {
        return (PeSTOs::defaults().mg[int(piece)][b2] * phase +
                PeSTOs::defaults().eg[int(piece)][b2] * (24 - phase)) / 24;
    };
    check_pair("4k3/8/8/8/8/8/1N6/4K3 w - - 0 1", "4k3/1n6/8/8/8/8/8/4K3 b - - 0 1",
               tapered(Piece::WHITE_KNIGHT, 1));
    check_pair("4k3/8/8/8/8/8/1B6/4K3 w - - 0 1", "4k3/1b6/8/8/8/8/8/4K3 b - - 0 1",
               tapered(Piece::WHITE_BISHOP, 1));
    check_pair("4k3/8/8/8/8/8/1R6/4K3 w - - 0 1", "4k3/1r6/8/8/8/8/8/4K3 b - - 0 1",
               tapered(Piece::WHITE_ROOK, 2));
    check_pair("4k3/8/8/8/8/8/1Q6/4K3 w - - 0 1", "4k3/1q6/8/8/8/8/8/4K3 b - - 0 1",
               tapered(Piece::WHITE_QUEEN, 4));

    // A quiet leaf must score equally for either side to move after mirroring.
    Engine engine;
    if (!engine.set_position("7k/8/8/8/8/8/PPPPPPPP/4K3 w - - 0 1")) return 1;
    const int white = engine.search(1).score;
    if (!engine.set_position("4k3/pppppppp/8/8/8/8/8/7K b - - 0 1")) return 1;
    const int black = engine.search(1).score;
    if (white != black) {
        std::cerr << "Mirrored quiescence scores differ: " << white << " vs " << black << '\n';
        return 1;
    }
}
