// src/mcts_rave.cpp
#include "mcts_rave.h"
#include <chrono>
#include <cmath>

static double reward(int winner, int player)
{
    if (winner == 0)
        return 0.5;
    return winner == player ? 1.0 : 0.0;
}

// Add one child for every legal move
void MCTS_RAVE::expand(int node_idx, const Game &state)
{
    for (int move : state.legal_moves())
    {
        RaveNode child;
        child.parent = node_idx;
        child.move = move;
        child.player_just_moved = state.current_player();
        child.amaf_visits = rave_cfg_.initial_amaf_visits;
        child.amaf_wins = 0.5 * rave_cfg_.initial_amaf_visits;

        pool_[node_idx].children.push_back(pool_.size());
        pool_.push_back(child);
    }
}

// score = (1 - beta) * Q + beta * Q_amaf + exploration
int MCTS_RAVE::best_child(int node_idx) const
{
    const double k = rave_cfg_.equivalence_parameter;
    const double log_parent = log(pool_[node_idx].visits + 1.0);

    int best = -1;
    double best_score = -1.0;
    for (int c : pool_[node_idx].children)
    {
        const RaveNode &child = pool_[c];
        int n = child.visits;
        double q = (n > 0) ? (child.wins / n) : 0.5;

        if (rave_cfg_.enabled && child.amaf_visits > 0)
        {
            double q_amaf = child.amaf_wins / child.amaf_visits;
            double beta = n > 0 ? sqrt(k / (3.0 * n + k)) : 1.0;
            q = (1.0 - beta) * q + beta * q_amaf;
        }

        double score = q + mcts_cfg_.exploration_constant * sqrt(log_parent / (n + 1.0));
        if (score > best_score)
        {
            best_score = score;
            best = c;
        }
    }
    return best;
}

// Walk from the leaf to the root, updating real and AMAF results
void MCTS_RAVE::backpropagate(int leaf, int leaf_player, const vector<int> &played, int winner, int pass)
{
    // owner[p] = who played point p first after the current node (0 = nobody)
    vector<int> owner(pass, 0);
    for (int i = (int)played.size() - 1; i >= 0; --i)
        if (played[i] != pass)
            owner[played[i]] = (i % 2 == 0) ? leaf_player : -leaf_player;

    for (int idx = leaf; idx != -1; idx = pool_[idx].parent)
    {
        RaveNode &node = pool_[idx];
        node.visits++;
        node.wins += reward(winner, node.player_just_moved);

        int to_move = -node.player_just_moved;
        for (int c : node.children)
        {
            RaveNode &child = pool_[c];
            if (child.move != pass && owner[child.move] == to_move)
            {
                child.amaf_visits++;
                child.amaf_wins += reward(winner, to_move);
            }
        }

        // This node's move is part of the "later moves" for the nodes above
        if (node.parent != -1 && node.move != pass)
            owner[node.move] = node.player_just_moved;
    }
}

MoveResult MCTS_RAVE::select_move(const Game &root_game)
{
    auto start = chrono::steady_clock::now();
    const int pass = root_game.board().pass_move();

    pool_.clear();
    RaveNode root;
    root.player_just_moved = -root_game.current_player();
    pool_.push_back(root);
    expand(0, root_game);

    for (int iter = 0; iter < mcts_cfg_.iterations; ++iter)
    {
        Game state = root_game;
        int node = 0;

        // 1. Selection
        while (!pool_[node].children.empty())
        {
            node = best_child(node);
            state.step(pool_[node].move);
        }

        // 2. Expansion: only on the second visit to a leaf
        if (pool_[node].visits > 0 && !state.is_terminal())
        {
            expand(node, state);
            node = best_child(node);
            state.step(pool_[node].move);
        }

        // 3. Simulation
        vector<int> played;
        int winner = state.rollout(rng_, mcts_cfg_.rollout_limit, &played);

        // 4. Backpropagation
        backpropagate(node, state.current_player(), played, winner, pass);
    }

    // Pick the most visited move
    MoveResult res;
    res.move = pass;
    int most = 0;
    for (int c : pool_[0].children)
    {
        if (pool_[c].visits > most)
        {
            most = pool_[c].visits;
            res.move = pool_[c].move;
            res.value_estimate = pool_[c].wins / most;
        }
    }
    res.iterations = mcts_cfg_.iterations;
    res.time_ms = chrono::duration<double, milli>(chrono::steady_clock::now() - start).count();
    return res;
}
