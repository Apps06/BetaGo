#pragma once
#include "board.h"
#include "config.h"
#include <vector>

namespace Rules
{
    std::vector<int> get_legal_moves(const Board &board, int player, const GameConfig &cfg);
    bool apply_move(Board &board, int move, int player, const GameConfig &cfg);
    int compute_winner(const Board &board, double komi); // Returns 1 (Black), -1 (White), 0 (Draw)
}