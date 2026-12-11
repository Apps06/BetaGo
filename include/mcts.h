// include/mcts.h
#pragma once
#include "config.h"
#include "game.h"

class MCTS
{
public:
    explicit MCTS(const MCTSConfig &cfg) : cfg_(cfg) {}
    MoveResult select_move(const Game &root_game);

private:
    MCTSConfig cfg_;
};