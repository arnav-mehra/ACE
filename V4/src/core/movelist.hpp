#pragma once

#include "move.hpp"
#include <array>
#include <utility>
#include <vector>

class MoveList {
    // Keep ordinary nodes allocation-free. Large pseudo-legal lists can
    // exceed the inline capacity, especially when generating promotions.
    std::array<Move, 216> local;
    std::vector<Move> expanded;
    int cnt = 0;

    Move* data() { return expanded.empty() ? local.data() : expanded.data(); }

public:
    MoveList() = default;
    MoveList(const MoveList&) = default;
    MoveList& operator=(const MoveList&) = default;

    MoveList(MoveList&& other) noexcept { *this = std::move(other); }
    MoveList& operator=(MoveList&& other) noexcept {
        if (this != &other) {
            local = other.local;
            expanded = std::move(other.expanded);
            cnt = other.cnt;
            other.clear();
        }
        return *this;
    }

    Move& operator[](int i);
    void clear();
    int size() const { return cnt; }

    void add(Move m);
    template<class Castle>
    void add_castle(bool can_castle);
    template<class Color>
    void add_promos(Square from, Square to);

    void sort();

    void print();
};

inline Move& MoveList::operator[](int i) {
    return data()[i];
}

inline void MoveList::clear() {
    expanded.clear();
    cnt = 0;
}

inline void MoveList::add(Move m) {
    if (cnt < int(local.size())) {
        local[cnt] = m;
    } else {
        if (expanded.empty()) {
            expanded.reserve(2 * local.size());
            expanded.assign(local.begin(), local.end());
        }
        expanded.push_back(m);
    }
    ++cnt;
}

template<class Castle>
inline void MoveList::add_castle(bool can_castle) {
    if (can_castle) add(Move::make<Flag::CASTLE>(Castle::KING_PRE, Castle::KING_POST));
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
        std::cout << (i + 1) << ": " << data()[i].to_string() << '\n';
    }
}

inline void MoveList::sort() { // insertion sort
    Move* move_list = data();
    for (int i = 1; i < cnt; i++) {
        Move subject = move_list[i]; // save value of subject
        int j;
        for (j = i - 1; j >= 0 && subject > move_list[j]; j--) {
            move_list[j + 1] = move_list[j];
        }
        move_list[j + 1] = subject; // insert subject
    }
}
