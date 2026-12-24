#pragma once

#include "core/move.hpp"
#include <iostream>
#include <utility>
#include <vector>

class DrawHistory {
    struct Entry {
        U32 hash;
        std::size_t last_irreversible;
    };

    std::vector<Entry> history;

public:
    void reset(U64 hash) {
        history.clear();
        history.push_back({U32(hash), 0});
    }

    void push_position(Move& move, U64 hash) {
        const auto last = move.get_reversable()
            ? history.back().last_irreversible : history.size();
        history.push_back({U32(hash), last});
    }

    void pop_position() {
        history.pop_back();
    }

    std::pair<int, int> get_rule_stats() const {
        const auto& current = history.back();
        int repetitions = 0;
        for (auto i = current.last_irreversible; i < history.size(); ++i) {
            repetitions += history[i].hash == current.hash;
        }
        return {repetitions, int(history.size() - 1 - current.last_irreversible)};
    }

    bool is_draw() const {
        const auto [repetitions, halfmoves] = get_rule_stats();
        return repetitions >= 3 || halfmoves >= 100;
    }

    void print() const {
        for (std::size_t i = 0; i < history.size(); ++i) {
            std::cout << i << ": " << (i != history[i].last_irreversible) << " "
                      << std::hex << history[i].hash << std::dec << '\n';
        }
        const auto [repetitions, halfmoves] = get_rule_stats();
        std::cout << "reps: " << repetitions << "\nlast_non_reversable: "
                  << history.back().last_irreversible << "\nreversable_cnt: "
                  << halfmoves << "\nis_draw(): " << is_draw() << '\n';
    }
};
