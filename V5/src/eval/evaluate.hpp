#pragma once

#include "position/board.hpp"

namespace Evaluate {
    void init();
    I16 piece_val(Board& board);
    I16 pestos(Board& board);
}
