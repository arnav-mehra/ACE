#pragma once

#include "history.hpp"
#include "see.hpp"
#include "position/board.hpp"
#include <algorithm>
#include <span>
#include <unordered_map>

// Only the root has the same set of moves on every iteration.
class RootMoveOrder {
    struct Counts {
        U64 previous = 0;
        U64 current = 0;
    };
    std::unordered_map<U32, Counts> counts;

public:
    void record(Move move, U64 nodes) {
        counts[move.get_masked()].current += nodes;
    }

    void complete_iteration() {
        for (auto& [key, entry] : counts) {
            entry.previous = entry.current;
            entry.current = 0;
        }
    }

    void apply(MoveList& moves, Move priority) const {
        if (counts.empty() || moves.size() < 2) return;
        // The normal ordering already put the previous best move first.
        const int first = moves[0].get_masked() == priority.get_masked() ? 1 : 0;
        auto cost = [&](Move move) -> U64 {
            auto it = counts.find(move.get_masked());
            return it == counts.end() ? 0 : it->second.previous;
        };
        auto* begin = &moves[0];
        std::stable_sort(begin + first, begin + moves.size(), [&](Move a, Move b) {
            return cost(a) > cost(b);
        });
    }
};

namespace MoveOrdering {
    constexpr U32 MAX_SCORE = (1U << 11) - 1U;

    inline int capture_base(const Parameters& p) {
        return p.order[5] - p.order[0] + p.quiet_cap + 1;
    }

    // With no promotions or priority move, a quiet can only get a history
    // or killer score. It wins a packed tie because its capture field is NA.
    inline bool beats_quiets(const Parameters& p, Move capture) {
        int ceiling = p.quiet_cap;
        if (p.killers) ceiling = std::max(ceiling, capture_base(p) + p.killer_offset);
        return capture.get_score() > U32(ceiling);
    }

    template<class Color>
    inline U32 score(const Parameters& p, KillerTable& killers, Board& board,
                     Move& move, Move& priority, U16 depth) {
        if (move.get_masked() == priority.get_masked()) return MAX_SCORE;

        const auto piece = board.get_board(move.get_from());
        const auto captured = move.get_capture();
        const auto flag = move.get_flag();
        const bool promotion = flag >= Flag::KNIGHT_PROMO;
        const int base = capture_base(p);
        // Keep extreme profiles within the packed score field and below the PV.
        auto rank = [](int value) { return std::clamp(value, 0, int(MAX_SCORE) - 1); };
        const int bonus = promotion ? p.promotion[int(flag) - int(Flag::KNIGHT_PROMO)] : 0;
        if (captured != Piece::NA) {
            const int capture = base + p.order[int(captured) % 6] - p.order[int(piece) % 6];
            // Leave quiescence and special moves on their existing scores.
            if (depth && p.see_order && flag == Flag::REGULAR) {
                const U64 after = board.get_occ() & ~move.get_from_bit();
                // At score 1 a capture beats zero-history quiets, but loses
                // ties to quiets because their capture field is Piece::NA.
                if (SEE::loses_material<Color>(board, move, piece, after)) return 1;
                // Keep safe captures above the default killer score.
                return rank(std::max(base, capture));
            }
            return rank(capture + (promotion ? bonus - p.capture_promotion_penalty : 0));
        }
        // Quiescence never records killers at depth zero.
        if (depth && killers.has_quiet(move, depth, p)) return rank(base + p.killer_offset);
        if (promotion) return rank(base - p.order[0] + bonus);
        return killers.history[piece <= Piece::WHITE_KING][move.get_from()][move.get_to()];
    }

    // Select only the next move. Compare the packed words so ties follow MoveList::sort.
    inline void pick_next(std::span<Move> remaining) {
        Move* best = remaining.data();
        for (Move& candidate : remaining.subspan(1)) {
            if (candidate > *best) best = &candidate;
        }
        if (best != remaining.data()) std::swap(remaining.front(), *best);
    }

    // Only take a priority move that was generated for this position.
    inline bool take_priority(std::span<Move> moves, Move priority) {
        for (Move& move : moves) {
            if (move.get_masked() != priority.get_masked()) continue;
            std::swap(moves.front(), move);
            moves.front().set_score(MAX_SCORE);
            return true;
        }
        return false;
    }

    template<class Color>
    void score_moves(const Parameters& p, KillerTable& killers, Board& board,
                     std::span<Move> moves, Move priority, U16 depth) {
        for (Move& move : moves)
            move.set_score(score<Color>(p, killers, board, move, priority, depth));
    }

    template<class Color, GenType type>
    void generate(const Parameters& p, KillerTable& killers, Board& board, MoveList& moves,
                  Context& ctx, const Board::KingSafety& safety, Move priority = {}, U16 depth = 0) {
        // A later stage appends to an already scored list. Growth can relocate it.
        const int first = moves.size();
        board.gen_moves<Color, type>(moves, ctx, &safety);
        score_moves<Color>(p, killers, board, moves.view().subspan(first), priority, depth);
    }
}
