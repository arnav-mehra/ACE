#pragma once

#include "position/board.hpp"

namespace Neural {
    // Static centipawns from White's perspective, as for PeSTO.
    I16 evaluate(const Board& board, const Context& ctx, bool white);
}
