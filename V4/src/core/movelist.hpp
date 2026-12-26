#pragma once

#include "move.hpp"
#include <array>
#include <span>
#include <utility>
#include <vector>

class MoveList {
    // Keep ordinary nodes allocation-free. Large pseudo-legal lists can
    // exceed the inline capacity, especially when generating promotions.
    std::array<Move, 96> local;
    std::vector<Move> expanded;
    int cnt = 0;

    // Keep vector allocation and copying out of the common insertion path.
    [[gnu::noinline]] void add_overflow(Move m) {
        if (expanded.empty()) {
            expanded.reserve(2 * local.size());
            expanded.assign(local.begin(), local.end());
        }
        expanded.push_back(m);
    }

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

    // Finish generating moves before iterating. Adding or clearing invalidates the view.
    std::span<Move> view() { return {data(), static_cast<std::size_t>(cnt)}; }

    void add(Move m);
    void add(Move m, Piece captured, bool reversible) {
        m.set_metadata(captured, reversible);
        add(m);
    }
    template<class Castle>
    void add_castle(bool can_castle);
    template<class Color>
    void add_promos(Square from, Square to, Piece captured = Piece::NA);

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
    if (cnt < int(local.size())) [[likely]] {
        local[cnt] = m;
    } else {
        add_overflow(m);
    }
    ++cnt;
}

template<class Castle>
inline void MoveList::add_castle(bool can_castle) {
    if (can_castle) add(Move::make<Flag::CASTLE>(Castle::KING_PRE, Castle::KING_POST), Piece::NA, true);
}

template<class Color>
inline void MoveList::add_promos(Square from, Square to, Piece captured) {
    for (Flag flag : {Flag::QUEEN_PROMO, Flag::ROOK_PROMO, Flag::BISHOP_PROMO, Flag::KNIGHT_PROMO}) {
        add(Move(from, to, flag), captured, false);
    }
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
