// include/mcts.h
#pragma once
#include "config.h"
#include "game.h"
#include <random>

class MCTS
{
public:
    explicit MCTS(const MCTSConfig &cfg);
    MoveResult select_move(const Game &root_game);

private:
    MCTSConfig cfg_;
    std::mt19937_64 rng_;
};