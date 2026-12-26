#pragma once

#include "core/move.hpp"
#include <bit>
#include <iostream>
#include <utility>
#include <vector>

class DrawHistory {
    struct Entry {
        U64 hash;
        std::size_t last_irreversible;
    };

    // Keep space for sibling moves after undo. Longer games grow on demand.
    std::vector<Entry> history = std::vector<Entry>(64);
    std::size_t count = 0;
    U16 initial_halfmoves = 0;

    void push(Entry entry) {
        if (count == history.size()) [[unlikely]] history.resize(2 * count + 1);
        history[count++] = entry;
    }

    // A FEN supplies elapsed halfmoves, not the positions that preceded it.
    int halfmove_clock() const {
        const auto first = history[count - 1].last_irreversible;
        return int(count - 1 - first) + (first == 0 ? initial_halfmoves : 0);
    }

public:
    void reset(U64 hash, U16 halfmoves = 0) {
        initial_halfmoves = halfmoves;
        count = 0;
        push({hash, 0});
    }

    void push_position(Move& move, U64 hash) {
        const auto last = move.get_reversable()
            ? history[count - 1].last_irreversible : count;
        push({hash, last});
    }

    // No sequence spanning a synthetic pass is a legal repetition.
    void push_null(U64 hash) {
        push({hash, count});
    }

    void pop_position() {
        --count;
    }

    std::pair<int, int> get_rule_stats() const {
        const auto& current = history[count - 1];
        int repetitions = 0;
        for (auto i = current.last_irreversible; i < count; ++i) {
            repetitions += history[i].hash == current.hash;
        }
        return {repetitions, halfmove_clock()};
    }

    // The board key alone cannot distinguish lines with different draw
    // possibilities. Only positions since the last irreversible move matter.
    U64 prior_hash() const {
        const auto first = history[count - 1].last_irreversible;
        U64 key = halfmove_clock();
        for (auto i = first; i + 1 < count; ++i) {
            key = std::rotl(key, 13) + history[i].hash;
        }
        return key;
    }

    bool possible_claim_next() const {
        if (halfmove_clock() >= 99) return true;
        // The resulting side to move must have occurred twice already.
        const auto first = history[count - 1].last_irreversible;
        for (auto end = count; end >= first + 8; end -= 2) {
            for (auto i = end - 6; ; i -= 2) {
                if (history[i].hash == history[end - 2].hash) return true;
                if (i < first + 2) break;
            }
        }
        return false;
    }

    enum class Status { None, Claimable, Automatic };

    Status status() const {
        // Threefold needs two cycles of at least four plies each. A FEN can
        // already be near the fifty-move threshold even with a short history.
        const auto plies = count - 1 - history[count - 1].last_irreversible;
        if (plies < 8 && halfmove_clock() < 100) return Status::None;

        const auto [repetitions, halfmoves] = get_rule_stats();
        if (repetitions >= 5 || halfmoves >= 150) return Status::Automatic;
        if (repetitions >= 3 || halfmoves >= 100) return Status::Claimable;
        return Status::None;
    }

    bool is_draw() const {
        return status() != Status::None;
    }

    void print() const {
        for (std::size_t i = 0; i < count; ++i) {
            std::cout << i << ": " << (i != history[i].last_irreversible) << " "
                      << std::hex << history[i].hash << std::dec << '\n';
        }
        const auto [repetitions, halfmoves] = get_rule_stats();
        std::cout << "reps: " << repetitions << "\nlast_non_reversable: "
                  << history[count - 1].last_irreversible << "\nreversable_cnt: "
                  << halfmoves << "\nis_draw(): " << is_draw() << '\n';
    }
};
