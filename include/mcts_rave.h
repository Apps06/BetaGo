// include/mcts_rave.h
#pragma once
#include "config.h"
#include "game.h"
#include <random>
#include <vector>

using namespace std;

struct RaveNode
{
    int parent = -1;
    int move = -1;
    int player_just_moved = 0;
    int visits = 0; // real results
    double wins = 0.0;
    int amaf_visits = 0; // "all moves as first" results
    double amaf_wins = 0.0;
    vector<int> children;
};

class MCTS_RAVE
{
public:
    MCTS_RAVE(const MCTSConfig &mcts_cfg, const RaveConfig &rave_cfg)
        : mcts_cfg_(mcts_cfg), rave_cfg_(rave_cfg), rng_(mcts_cfg.random_seed) {}
    MoveResult select_move(const Game &root_game);

private:
    MCTSConfig mcts_cfg_;
    RaveConfig rave_cfg_;
    mt19937_64 rng_;
    vector<RaveNode> pool_;

    void expand(int node_idx, const Game &state);
    int best_child(int node_idx) const;
    void backpropagate(int leaf, int leaf_player, const vector<int> &played, int winner, int pass);
};
