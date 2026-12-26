#pragma once

#include "position/init.hpp"
#include "eval/evaluate.hpp"

inline void init() {
    init_position();
    Evaluate::init();
}
