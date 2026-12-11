// src/mcts.cpp
#include "mcts.h"

MoveResult MCTS::select_move(const Game &root_game)
{
    MoveResult res;
    res.move = root_game.board().pass_move();
    return res;
}