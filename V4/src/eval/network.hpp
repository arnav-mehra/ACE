#pragma once

#include "position/board.hpp"

#include <array>
#include <vector>

namespace Neural {
    // Static centipawns from White's perspective, as for PeSTO.
    I16 evaluate(const Board& board, const Context& ctx, bool white);

    I16 evaluate044(const Board& board, const Context& ctx, bool white);

    I16 evaluate208(const Board& board, const Context& ctx, bool white);

    // A searcher uses one network. Pieces, turn and castling rights determine
    // all its inputs, so cached scores remain valid across searches.
    class Cache {
        struct Entry {
            std::array<U8, 64> pieces;
            I16 score;
            U8 rights = 0xff;
            bool white;
        };
        std::vector<Entry> entries;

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
