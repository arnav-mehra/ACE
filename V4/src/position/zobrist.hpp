#pragma once

#include "core/types.hpp"
#include <cstdlib>

#define IMAX_BITS(m) ((m)/((m)%255+1) / 255%255*8 + 7-86/((m)%255+12))
#define RAND_MAX_WIDTH IMAX_BITS(RAND_MAX)

namespace ZOBRIST {
    inline U64 piece_rands[16][64];
    inline U64 turn_rand;
    inline U64 castling[16];
    inline U64 ep_file[8];

    inline U64 get_rand() {
        U64 x = 0;
        for (int i = 0; i < 64; i += RAND_MAX_WIDTH) {
            x <<= RAND_MAX_WIDTH;
            x ^= (unsigned) rand();
        }
        return x;
    }

    inline void init() {
        turn_rand = get_rand();
        for (auto& key : castling) key = get_rand();
        for (auto& key : ep_file) key = get_rand();
        for (int i = 0; i < 12; i++) {
            for (int j = 0; j < 64; j++) {
                piece_rands[i][j] = get_rand();
            }
        }
        for (int i = 12; i < 16; i++) {
            for (int j = 0; j < 64; j++) {
                piece_rands[i][j] = 0;
            }
        }
    }
};
