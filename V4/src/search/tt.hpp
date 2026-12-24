#pragma once

#include "core/move.hpp"
#include "score.hpp"
#include "parameters.hpp"

#include <array>
#include <optional>
#include <vector>
#include <stdexcept>

struct MoveScore {
    Move move;
    I16 score;
};

class TranspositionTable {
public:
    struct Probe {
        Move move;
        std::optional<I16> cutoff;
    };

    // Two 24-byte cells per bucket.
    U64 hits = 0;
    U64 misses = 0;
    U64 cutoffs = 0;

    explicit TranspositionTable(bool enabled = true, int bits = Parameters::default_tt_bits) : enabled(enabled) {
        if (bits < 8 || bits > 22) throw std::invalid_argument("Invalid TT size");
        buckets = 1U << bits;
    }

    static constexpr std::size_t bucket_count = 1U << Parameters::default_tt_bits;

    void clear_cells() { table.clear(); }

    Probe probe(U64 key, U64 history, U16 depth, int ply, I16 alpha, I16 beta) {
        if (!enabled) return {};
        if (!table.empty()) {
            for (const Cell& cell : table[index(key)]) {
                if (!cell.depth || cell.key != key) continue;
                ++hits;
                // Move ordering is safe across histories and search depths.
                if (cell.depth >= depth && cell.history == history) {
                    const I16 score = adjust_mate(cell.score, -ply);
                    if (cell.bound == Bound::Exact ||
                        (cell.bound == Bound::Lower && score >= beta) ||
                        (cell.bound == Bound::Upper && score <= alpha)) {
                        ++cutoffs;
                        return {cell.move, score};
                    }
                }
                return {cell.move, std::nullopt};
            }
        }
        ++misses;
        return {};
    }

    void store(U64 key, U64 history, U16 depth, int ply, I16 alpha, I16 beta, MoveScore best) {
        if (!enabled || depth == 0) return;
        if (table.empty()) table.resize(buckets);
        const auto bound = best.score <= alpha ? Bound::Upper
                         : best.score >= beta  ? Bound::Lower : Bound::Exact;

        // Select a slot after searching the children. They may have replaced
        // either entry since the probe. Keep the deeper entry on collisions.
        auto& bucket = table[index(key)];
        Cell* target = &bucket[0];
        for (auto& cell : bucket) {
            if (cell.depth && cell.key == key) {
                if (cell.depth > depth || (cell.depth == depth && cell.history == history &&
                    cell.bound == Bound::Exact && bound != Bound::Exact)) return;
                target = &cell;
                break;
            }
            if (cell.depth < target->depth) target = &cell;
        }
        *target = {key, history, best.move, adjust_mate(best.score, ply), U8(depth), bound};
    }

private:
    enum class Bound : U8 { Exact, Lower, Upper };
    struct Cell {
        U64 key;
        U64 history;
        Move move;
        I16 score;
        U8 depth; // Zero denotes an empty slot, even when the key is zero.
        Bound bound;
    };

    bool enabled;
    std::size_t buckets;
    std::vector<std::array<Cell, 2>> table;

    std::size_t index(U64 key) const { return key & (buckets - 1); }

    // Store mate distance from this position, then restore it from the new root.
    static I16 adjust_mate(I16 score, int ply) {
        if (!Mate::is_mate(score)) return score;
        return I16(score + (score > 0 ? ply : -ply));
    }
};
