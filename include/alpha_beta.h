// include/alpha_beta.h
#pragma once
#include "config.h"
#include "game.h"

class AlphaBeta
{
public:
    explicit AlphaBeta(const AlphaBetaConfig &cfg) : cfg_(cfg) {}
    MoveResult select_move(const Game &root_game);

private:
    AlphaBetaConfig cfg_;
};