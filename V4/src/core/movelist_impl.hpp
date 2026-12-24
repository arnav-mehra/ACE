#pragma once

#include "movelist.hpp"

MoveList::MoveList() {}

Move& MoveList::operator[](int i) {
    return move_list[i];
}

void MoveList::clear() {
    cnt = 0;
}

int& MoveList::size() {
    return cnt;
}

void MoveList::add(Move m) {
    move_list[cnt++] = m;
}

template<class Castle>
void MoveList::add_castle(bool can_castle) {
    const Move cmove = Move::make<Flag::CASTLE>(Castle::KING_PRE, Castle::KING_POST); 
    this->move_list[cnt] = cmove;
    cnt += can_castle;
}

template<class Color>
void MoveList::add_promos(Square from, Square to) {    
    this->add(Move::make<Flag::QUEEN_PROMO >(from, to));
    this->add(Move::make<Flag::ROOK_PROMO  >(from, to));
    this->add(Move::make<Flag::BISHOP_PROMO>(from, to));
    this->add(Move::make<Flag::KNIGHT_PROMO>(from, to));
}

void MoveList::print() {
    std::cout << "MOVES: " << cnt << '\n';
    for (int i = 0; i < cnt; i++) {
        std::cout << (i + 1) << ": " << move_list[i].to_string() << '\n';
    }
}

void MoveList::sort() { // insertion sort
    for (int i = 1; i < cnt; i++) {
        Move subject = move_list[i]; // save value of subject
        int j;
        for (j = i - 1; j >= 0 && subject > move_list[j]; j--) {
            move_list[j + 1] = move_list[j];
        }
        move_list[j + 1] = subject; // insert subject
    }
}
