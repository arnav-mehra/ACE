#include <array>
#include <cassert>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "../data.h"
#include "../piece.h"
#include "../move.h"
#include "../board.h"
#include "../evaluation.h"

int main() {
    // V2's pseudo-legal search can reach positions with a captured king.
    Board board;
    for (bool white : {true, false}) {
        board.turn = white;
        board.pieces[Piece::W_KING] = 0;
        board.pieces[Piece::B_KING] = 1ULL << 4;
        assert(board.evaluate() == (white ? -10000 : 10000));

        board.pieces[Piece::W_KING] = 1ULL << 60;
        board.pieces[Piece::B_KING] = 0;
        assert(board.evaluate() == (white ? 10000 : -10000));
    }
}
