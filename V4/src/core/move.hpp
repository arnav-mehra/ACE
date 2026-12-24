#pragma once

#include "data.hpp"
#include "types.hpp"
#include "bitboard.hpp"
#include "conversion.hpp"
#include <iostream>
#include <string>

struct Move {
    static U32 MOVE_MASK;

    U32 data; // [-----SC----|R|CAPT|FLAG|-FROM-|--TO--]

    Move();
    Move(U32 data);
    Move(Square from, Square to, Flag flag);

    template<Flag flag>
    static Move make(Square from, Square to);

    Piece  get_capture();
    U32    get_reversable();
    Flag   get_flag();
    Square get_from();
    Square get_to();
    U32&   get_raw();
    U32    get_masked();

    U64 get_from_bit();
    U64 get_to_bit();

    void set_metadata(Piece capture, bool reversible) {
        data = (data & 0xffffU) | (U32(capture) << 16) | (U32(reversible) << 20);
    }

    void set_score(U32 score) {
        data = get_masked() | (score << 21);
    }

    bool operator==(const Move& m);
    bool operator> (const Move& m);

    std::string to_string();
};

U32 Move::MOVE_MASK = (1U << 21) - 1U;