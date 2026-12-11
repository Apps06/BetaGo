// src/alpha_beta.cpp
#include "alpha_beta.h"

MoveResult AlphaBeta::select_move(const Game &root_game)
{
    MoveResult res;
    res.move = root_game.board().pass_move();
    return res;
}