#pragma once

#include "position/board.hpp"

#include <array>
#include <vector>

namespace Neural {
    // Static centipawns from White's perspective, as for PeSTO.
    I16 evaluate(const Board& board, const Context& ctx, bool white);

    // One lazy cache per searcher. Static scores only depend on the 389
    // inputs, so they remain valid across searches with the same network.
    class Cache {
        struct Entry {
            std::array<U8, 64> pieces;
            I16 score;
            U8 rights = 0xff;
            bool white;
        };
        std::vector<Entry> entries;

    public:
        I16 evaluate(const Board&, const Context&, bool white);
    };
}
