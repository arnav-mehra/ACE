#pragma once

#include "data.hpp"
#include "types.hpp"
#include "bitboard.hpp"
#include "conversion.hpp"
#include <iostream>
#include <string>

struct Move {
    static constexpr U32 MOVE_MASK = (1U << 21) - 1U;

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
        data = (data & ~(0x1fU << 16)) | (U32(capture) << 16) | (U32(reversible) << 20);
    }

    U32 get_score() const { return data >> 21; }

    void set_score(U32 score) {
        data = get_masked() | (score << 21);
    }

    bool operator==(const Move& m);
    bool operator> (const Move& m);

    std::string to_string();
};

inline Move::Move() {
    this->data = 0;
}

inline Move::Move(U32 data) {
    this->data = data;
}

inline Move::Move(Square from, Square to, Flag flag) {
    this->data = (
          ((U32)flag << 12)
        | ((U32)from << 6)
        | ((U32)to)
    );
}

template<Flag flag>
inline Move Move::make(Square from, Square to) {
    return Move(from, to, flag);
}

inline Piece Move::get_capture() {
    return (Piece)((data >> 16) & 0b1111);
}

inline Flag Move::get_flag() {
    return (Flag)((data >> 12) & 0b1111);
}

inline Square Move::get_from() {
    return (U32)((data >> 6) & 0b111111);
}

inline Square Move::get_to() {
    return (U32)((data >> 0) & 0b111111);
}

inline U32& Move::get_raw() {
    return data;
}

inline U32 Move::get_masked() {
    return data & Move::MOVE_MASK;
}

inline U32 Move::get_reversable() {
    return (data >> 20) & 0b1;
}

inline U64 Move::get_from_bit() {
    return 1ULL << this->get_from();
}

inline U64 Move::get_to_bit() {
    return 1ULL << this->get_to();
}

inline bool Move::operator==(const Move& m) {
    return this->data == m.data;
}

inline bool Move::operator>(const Move& m) {
    return this->data > m.data;
}

inline std::string Move::to_string() {
    std::string base = square_num_to_string((int)get_from())
                     + square_num_to_string((int)get_to());
    if ((int)this->get_flag() >= (int)Flag::KNIGHT_PROMO) {
        base += promo_flag_to_char(this->get_flag());
    }
    return base;
}
