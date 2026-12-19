// src/mcts.cpp
#include "mcts.h"
#include <chrono>
#include <limits>
#include <vector>

MCTS::MCTS(const MCTSConfig &cfg) : cfg_(cfg), rng_(cfg.random_seed) {}

MoveResult MCTS::select_move(const Game &root_game)
{
    auto start_time = std::chrono::steady_clock::now();

    MoveResult res;
    res.move = root_game.board().pass_move();

    if (root_game.is_terminal())
    {
        auto end_time = std::chrono::steady_clock::now();
        res.time_ms = std::chrono::duration<double, std::milli>(end_time - start_time).count();
        return res;
    }

    std::vector<int> legal = root_game.legal_moves();
    if (legal.empty() || cfg_.iterations <= 0)
    {
        auto end_time = std::chrono::steady_clock::now();
        res.time_ms = std::chrono::duration<double, std::milli>(end_time - start_time).count();
        return res;
    }

    const int root_player = root_game.current_player();
    std::vector<int> visits(legal.size(), 0);
    std::vector<double> wins(legal.size(), 0.0);

    // Flat Monte Carlo: distribute rollouts evenly across root moves (no UCT)
    for (int iter = 0; iter < cfg_.iterations; ++iter)
    {
        size_t idx = static_cast<size_t>(iter) % legal.size();

        Game state = root_game;
        state.step(legal[idx]);

        int winner = state.rollout(rng_, cfg_.rollout_limit);

        visits[idx]++;
        if (winner == root_player)
        {
            wins[idx] += 1.0;
        }
        else if (winner == 0)
        {
            wins[idx] += 0.5;
        }
    }

    size_t best_idx = 0;
    double best_value = -std::numeric_limits<double>::infinity();
    for (size_t i = 0; i < legal.size(); ++i)
    {
        if (visits[i] == 0)
            continue;

        double win_rate = wins[i] / static_cast<double>(visits[i]);
        if (win_rate > best_value)
        {
            best_value = win_rate;
            best_idx = i;
        }
    }

    auto end_time = std::chrono::steady_clock::now();
    res.move = legal[best_idx];
    res.value_estimate = best_value;
    res.time_ms = std::chrono::duration<double, std::milli>(end_time - start_time).count();
    res.iterations = cfg_.iterations;
    return res;
}