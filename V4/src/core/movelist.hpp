#pragma once

#include "move.hpp"
#include <array>

class MoveList {
    std::array<Move, MAX_NUM_MOVES> move_list;
    int cnt = 0;

public:
    MoveList();

    Move& operator[](int i);
    void clear();
    int& size();

    void add(Move m);
    template<class Castle>
    void add_castle(bool can_castle);
    template<class Color>
    void add_promos(Square from, Square to);

    void sort();

    void print();
};

inline MoveList::MoveList() {}

inline Move& MoveList::operator[](int i) {
    return move_list[i];
}

inline void MoveList::clear() {
    cnt = 0;
}

inline int& MoveList::size() {
    return cnt;
}

inline void MoveList::add(Move m) {
    move_list[cnt++] = m;
}

template<class Castle>
inline void MoveList::add_castle(bool can_castle) {
    const Move cmove = Move::make<Flag::CASTLE>(Castle::KING_PRE, Castle::KING_POST);
    this->move_list[cnt] = cmove;
    cnt += can_castle;
}

template<class Color>
inline void MoveList::add_promos(Square from, Square to) {
    this->add(Move::make<Flag::QUEEN_PROMO >(from, to));
    this->add(Move::make<Flag::ROOK_PROMO  >(from, to));
    this->add(Move::make<Flag::BISHOP_PROMO>(from, to));
    this->add(Move::make<Flag::KNIGHT_PROMO>(from, to));
}

inline void MoveList::print() {
    std::cout << "MOVES: " << cnt << '\n';
    for (int i = 0; i < cnt; i++) {
        std::cout << (i + 1) << ": " << move_list[i].to_string() << '\n';
    }
}

inline void MoveList::sort() { // insertion sort
    for (int i = 1; i < cnt; i++) {
        Move subject = move_list[i]; // save value of subject
        int j;
        for (j = i - 1; j >= 0 && subject > move_list[j]; j--) {
            move_list[j + 1] = move_list[j];
        }
        move_list[j + 1] = subject; // insert subject
    }
}
