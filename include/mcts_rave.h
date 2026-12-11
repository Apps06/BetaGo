// include/mcts_rave.h
#pragma once
#include "config.h"
#include "game.h"

class MCTS_RAVE
{
public:
    MCTS_RAVE(const MCTSConfig &mcts_cfg, const RaveConfig &rave_cfg)
        : mcts_cfg_(mcts_cfg), rave_cfg_(rave_cfg) {}
    MoveResult select_move(const Game &root_game);

private:
    MCTSConfig mcts_cfg_;
    RaveConfig rave_cfg_;
};