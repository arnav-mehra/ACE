#pragma once

#include "kmagics.hpp"
#include "mapped_moves.hpp"
#include "zobrist.hpp"

inline void init_position() {
    static const bool initialized = [] {
        MAPPED_MOVES::init();
        KMAGICS::init();
        ZOBRIST::init();
        return true;
    }();
    (void)initialized;
}
