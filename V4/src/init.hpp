#pragma once

#include "core/data.hpp"
#include "position/kmagics.hpp"
#include "position/mapped_moves.hpp"
#include "position/zobrist.hpp"
#include "eval/pesto.hpp"

void init() {
    MAPPED_MOVES::init();
    KMAGICS::init();
    ZOBRIST::init();
    PeSTOs::init();
}