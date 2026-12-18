#pragma once
#include "board.h"
#include "config.h"
#include <vector>

namespace Rules
{
    std::vector<int> get_legal_moves(const Board &board, int player, const GameConfig &cfg, int ko_point);
    // Returns false (board unchanged) if the move is illegal. Updates ko_point.
    bool apply_move(Board &board, int move, int player, const GameConfig &cfg, int &ko_point);
    bool is_eye(const Board &board, int point, int player);
    int compute_winner(const Board &board, double komi); // Returns 1 (Black), -1 (White), 0 (Draw)
}
