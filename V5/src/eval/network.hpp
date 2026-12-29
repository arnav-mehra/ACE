#pragma once

#include "position/board.hpp"

#include <array>
#include <vector>

namespace Neural {
    // Static centipawns from White's perspective, as for PeSTO.
    I16 evaluate(const Board& board, const Context& ctx, bool white);

    I16 evaluate044(const Board& board, const Context& ctx, bool white);

    I16 evaluate_q16_128(const Board& board, const Context& ctx, bool white);

    I16 evaluate_q16(const Board& board, const Context& ctx, bool white);

    I16 evaluate447(const Board& board, const Context& ctx, bool white);

    I16 evaluate208(const Board& board, const Context& ctx, bool white);

    // A searcher uses one network. Pieces, turn and castling rights determine
    // all its inputs, so cached scores remain valid across searches.
    class Cache {
        using Pieces = std::array<U8, 64>;
        using Packed = std::array<U8, 32>;
        struct alignas(64) Entry {
            Packed pieces;
            I16 score;
            U16 tag = 0xffff; // Valid tags use only the low 15 bits.
        };
        std::vector<Entry> entries;

        // The mover-relative network flips the board for Black. Keep the most recent piece sum
        // for each perspective local to this searcher, independent of undo.
        struct Accumulator {
            std::array<float, 64> sum{};
            Pieces pieces{};
            unsigned remaining = 0;
        };
        Accumulator mover[2];

        struct IntegerAccumulator {
            std::array<I16, 128> sum{};
            Pieces pieces{};
            U64 occupied = 0;
            bool initialized = false;
            U8 rights = 0;
        };
        IntegerAccumulator q16[2];
        template<bool white, typename Net>
        I16 incremental_q16(const Board&, const Context&, const Pieces&);

        template<bool white, const auto& weights>
        I16 incremental(const Board&, const Context&, const Pieces&);
        I16 evaluate_mover(const Board&, const Context&, bool white, const Pieces&);

        using Evaluator = decltype(&Neural::evaluate);
        Evaluator predict;

    public:
        explicit Cache(Evaluator evaluator = Neural::evaluate) : predict(evaluator) {}
        I16 uncached(const Board& board, const Context& ctx, bool white) const {
            return predict(board, ctx, white);
        }
        I16 evaluate(const Board&, const Context&, bool white);
    };
}
