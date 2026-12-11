// src/mcts_rave.cpp
#include "mcts_rave.h"

MoveResult MCTS_RAVE::select_move(const Game &root_game)
{
    MoveResult res;
    res.move = root_game.board().pass_move();
    return res;
}