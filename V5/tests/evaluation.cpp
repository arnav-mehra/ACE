#include "engine.hpp"
#include "eval/pesto.hpp"
#include "init.hpp"

#if defined(__aarch64__) && defined(__ARM_NEON)
#include "eval/neural/q16_neon.hpp"
#include <algorithm>
#include <random>
#endif

#include <cstdlib>
#include <iostream>

namespace {
#if defined(__aarch64__) && defined(__ARM_NEON)
template<std::size_t Width>
void check_neon() {
    std::mt19937 rng(42);
    constexpr auto blocked = Neural::Q16::block_weights([] {
        std::array<I16, Width * 4> weights{};
        for (std::size_t i = 0; i < weights.size(); ++i)
            weights[i] = int(i * 29 % 997) - 498;
        return weights;
    }());
    const std::array<I32, 4> factor{17, -123456, 55, 987654};
    std::array<I16, Width> h{}, scale{};
    for (I32 bias : {-2147483598, -151, -150, -149, -50, -49, 0, 50, 2147483647}) {
        const std::array<I32, 4> offset{bias, 0, 0, 0};
        const I64 expected = I64(bias < 0 ? (bias - 50) / 100 : bias) * factor[0];
        if (Neural::Q16::neon_output(h, scale, blocked, offset, factor) != expected) {
            std::cerr << "Incorrect Q16 rounding at " << bias << '\n';
            std::exit(1);
        }
    }
    const std::array<I32, 4> offset{-23456, 45678, -12345, 34567};
    for (int trial = 0; trial < 1024; ++trial) {
        auto dots = offset;
        for (std::size_t i = 0; i < Width; ++i) {
            h[i] = I16(rng());
            scale[i] = I16(rng() % 32768);
            const int a = std::clamp((h[i] * scale[i] + 128) >> 8, 0, 32767);
            const int x = (((a * a + 16384) >> 15) + 1) >> 1;
            for (int j = 0; j < 4; ++j)
                dots[j] += x * (int((j * Width + i) * 29 % 997) - 498);
        }
        I64 expected = 0;
        for (int j = 0; j < 4; ++j)
            expected += I64(dots[j] < 0 ? (dots[j] - 50) / 100 : dots[j]) * factor[j];
        if (Neural::Q16::neon_output(h, scale, blocked, offset, factor) != expected) {
            std::cerr << "Incorrect Q16 vector result at width " << Width << '\n';
            std::exit(1);
        }
    }
}
#endif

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
#if defined(__aarch64__) && defined(__ARM_NEON)
    check_neon<64>();
    check_neon<128>();
#endif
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

    for (auto predict : {Neural::evaluate_q16_128, Neural::evaluate_q16, Neural::evaluate447, Neural::evaluate208}) {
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

    // The same pieces can have any subset of rights after a jump between
    // search branches. Force a single cache slot and compare both perspectives
    // with a fresh sum after every transition, including restored rights.
    for (auto predict : {Neural::evaluate_q16_128, Neural::evaluate_q16}) {
        Neural::Cache cache(predict);
        Board board;
        bool turn;
        auto ctx = board.from_fen("r3k2r/8/8/3pP3/8/8/8/R3K2R w KQkq -", turn);
        ctx.hash = 0;
        for (int from = 0; from < 16; ++from) {
            for (int to = 0; to < 16; ++to) {
                for (int rights : {from, to}) {
                    ctx.rights = static_cast<U8>(rights);
                    for (bool white : {false, true}) {
                        if (cache.evaluate(board, ctx, white) != predict(board, ctx, white)) {
                            std::cerr << "Incorrect Q16 score after changing castling rights\n";
                            return 1;
                        }
                    }
                }
            }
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
