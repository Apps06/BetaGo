#pragma once
#include "config.h"
#include "game.h"
#include <random>
#include <vector>

struct UCTNode
{
    int parent = -1;
    int move = -1;
    int player_just_moved = 0;
    int visits = 0;
    double wins = 0.0;
    std::vector<int> children;
    std::vector<int> untried_moves;
};

class MCTS_UCT
{
public:
    explicit MCTS_UCT(const MCTSConfig &cfg);
    MoveResult select_move(const Game &root_game);

private:
    MCTSConfig cfg_;
    std::mt19937_64 rng_;
    std::vector<UCTNode> pool_;

    int best_uct_child(int node_idx) const;
};