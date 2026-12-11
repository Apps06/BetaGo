#include "mcts_uct.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

MCTS_UCT::MCTS_UCT(const MCTSConfig &cfg) : cfg_(cfg), rng_(cfg.random_seed) {}

int MCTS_UCT::best_uct_child(int node_idx) const
{
    const UCTNode &parent = pool_[node_idx];
    double log_parent = std::log(static_cast<double>(parent.visits));

    int best_idx = -1;
    double best_score = -std::numeric_limits<double>::infinity();

    for (int child_idx : parent.children)
    {
        const UCTNode &child = pool_[child_idx];
        if (child.visits == 0)
        {
            return child_idx;
        }

        double exploitation = child.wins / static_cast<double>(child.visits);
        double exploration = cfg_.exploration_constant *
                             std::sqrt(log_parent / static_cast<double>(child.visits));
        double ucb1 = exploitation + exploration;

        if (ucb1 > best_score)
        {
            best_score = ucb1;
            best_idx = child_idx;
        }
    }
    return best_idx;
}

MoveResult MCTS_UCT::select_move(const Game &root_game)
{
    auto start_time = std::chrono::steady_clock::now();

    pool_.clear();
    pool_.reserve(cfg_.iterations + 1);

    // Create root node (index 0)
    UCTNode root;
    root.player_just_moved = -root_game.current_player();
    root.untried_moves = root_game.legal_moves();
    pool_.push_back(std::move(root));

    for (int iter = 0; iter < cfg_.iterations; ++iter)
    {
        int node_idx = 0;
        Game state = root_game;

        // 1. SELECTION: Walk down while node is fully expanded and has children
        while (pool_[node_idx].untried_moves.empty() && !pool_[node_idx].children.empty())
        {
            node_idx = best_uct_child(node_idx);
            state.step(pool_[node_idx].move);
        }

        // 2. EXPANSION: If non-terminal and untried moves remain, expand one child
        if (!state.is_terminal() && !pool_[node_idx].untried_moves.empty())
        {
            auto &untried = pool_[node_idx].untried_moves;
            std::uniform_int_distribution<size_t> dist(0, untried.size() - 1);
            size_t pick = dist(rng_);

            int move = untried[pick];
            // O(1) swap-and-pop removal
            untried[pick] = untried.back();
            untried.pop_back();

            UCTNode child;
            child.parent = node_idx;
            child.move = move;
            // Capture mover BEFORE state.step(move) flips current_player()
            child.player_just_moved = state.current_player();

            state.step(move);
            if (!state.is_terminal())
            {
                child.untried_moves = state.legal_moves();
            }

            int child_idx = static_cast<int>(pool_.size());
            pool_.push_back(std::move(child));
            pool_[node_idx].children.push_back(child_idx);
            node_idx = child_idx;
        }

        // 3. SIMULATION: Run random rollout from `state`
        int winner = state.rollout(rng_, cfg_.rollout_limit);

        // 4. BACKPROPAGATION: Walk back up to root (parent == -1)
        while (node_idx != -1)
        {
            pool_[node_idx].visits++;
            if (winner == pool_[node_idx].player_just_moved)
            {
                pool_[node_idx].wins += 1.0;
            }
            else if (winner == 0)
            {
                pool_[node_idx].wins += 0.5;
            }
            node_idx = pool_[node_idx].parent;
        }
    }

    // Pick child with highest visit count
    int best_child = -1;
    int max_visits = -1;
    for (int c : pool_[0].children)
    {
        if (pool_[c].visits > max_visits)
        {
            max_visits = pool_[c].visits;
            best_child = c;
        }
    }

    auto end_time = std::chrono::steady_clock::now();
    MoveResult res;
    res.time_ms = std::chrono::duration<double, std::milli>(end_time - start_time).count();
    res.iterations = cfg_.iterations;
    if (best_child != -1)
    {
        res.move = pool_[best_child].move;
        res.value_estimate = pool_[best_child].wins / std::max(1, pool_[best_child].visits);
    }
    else
    {
        res.move = root_game.board().pass_move();
    }
    return res;
}