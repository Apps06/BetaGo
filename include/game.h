#pragma once
#include "board.h"
#include "config.h"
#include <random>
#include <vector>

struct MoveResult
{
    int move = -1;
    double value_estimate = 0.0; // Win probability / value from root player's perspective
    double time_ms = 0.0;
    int iterations = 0;
};

class Game
{
public:
    explicit Game(const GameConfig &cfg);

    int current_player() const { return current_player_; }
    const Board &board() const { return board_; }
    const GameConfig &config() const { return cfg_; }

    std::vector<int> legal_moves() const;
    bool step(int move);
    bool is_terminal() const;
    int winner() const;

    // Shared random playout for MCTS, UCT, and RAVE (optional move_log for RAVE)
    int rollout(std::mt19937_64 &rng, int rollout_limit, std::vector<int> *played_moves = nullptr) const;

private:
    GameConfig cfg_;
    Board board_;
    int current_player_ = 1;
    int consecutive_passes_ = 0;
    int move_count_ = 0;
    int ko_point_ = -1; // Point that may not be played this turn (-1 = none)
};