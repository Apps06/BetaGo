// src/alpha_beta.cpp
#include "alpha_beta.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <utility>

namespace
{
    constexpr double kInf = 1e9;
    constexpr double kTerminalWin = 10000.0;
} // namespace

AlphaBeta::AlphaBeta(const AlphaBetaConfig &cfg) : cfg_(cfg) {}

double AlphaBeta::evaluate_stones(const Board &board, double komi) const
{
    double black = 0.0;
    double white = komi;
    const int n = board.num_cells();
    for (int i = 0; i < n; ++i)
    {
        int8_t cell = board.at(i);
        if (cell == 1)
            black += 1.0;
        else if (cell == -1)
            white += 1.0;
    }
    return black - white;
}

double AlphaBeta::evaluate_territory(const Board &board, double komi) const
{
    const int size = board.size();
    const int n = board.num_cells();
    const int max_dist = 2 * (size - 1);

    double black_stones = 0.0;
    double white_stones = 0.0;
    double black_territory = 0.0;
    double white_territory = 0.0;
    double black_liberties = 0.0;
    double white_liberties = 0.0;
    double black_center = 0.0;
    double white_center = 0.0;

    std::vector<uint8_t> visited(n, 0);
    std::vector<int> bfs_queue;
    bfs_queue.reserve(n);

    for (int i = 0; i < n; ++i)
    {
        int8_t cell = board.at(i);
        if (cell != 0)
        {
            int r = i / size;
            int c = i % size;
            int dist = std::abs(2 * r - (size - 1)) + std::abs(2 * c - (size - 1));
            double center_bonus = static_cast<double>(max_dist - dist);

            if (cell == 1)
            {
                black_stones += 1.0;
                black_center += center_bonus;
            }
            else
            {
                white_stones += 1.0;
                white_center += center_bonus;
            }
        }
        else
        {
            // Count empty-intersection liberties adjacent to each side
            bool adj_black = false;
            bool adj_white = false;
            for (int nb : board.neighbors(i))
            {
                if (nb == -1)
                    continue;
                int8_t v = board.at(nb);
                if (v == 1)
                    adj_black = true;
                else if (v == -1)
                    adj_white = true;
            }
            if (adj_black)
                black_liberties += 1.0;
            if (adj_white)
                white_liberties += 1.0;

            // Flood-fill connected empty region for surrounded territory (Tromp-Taylor)
            if (!visited[i])
            {
                visited[i] = 1;
                bfs_queue.clear();
                bfs_queue.push_back(i);

                bool touches_black = false;
                bool touches_white = false;
                size_t head = 0;

                while (head < bfs_queue.size())
                {
                    int curr = bfs_queue[head++];
                    for (int nb : board.neighbors(curr))
                    {
                        if (nb == -1)
                            continue;
                        int8_t v = board.at(nb);
                        if (v == 0)
                        {
                            if (!visited[nb])
                            {
                                visited[nb] = 1;
                                bfs_queue.push_back(nb);
                            }
                        }
                        else if (v == 1)
                        {
                            touches_black = true;
                        }
                        else if (v == -1)
                        {
                            touches_white = true;
                        }
                    }
                }

                if (touches_black && !touches_white)
                    black_territory += static_cast<double>(bfs_queue.size());
                else if (touches_white && !touches_black)
                    white_territory += static_cast<double>(bfs_queue.size());
            }
        }
    }

    double black_score = black_stones + black_territory +
                         0.15 * black_liberties + 0.05 * black_center;
    double white_score = white_stones + white_territory + komi +
                         0.15 * white_liberties + 0.05 * white_center;
    return black_score - white_score;
}

double AlphaBeta::evaluate(const Game &state, int perspective) const
{
    double black_minus_white = 0.0;
    if (cfg_.evaluation_mode == "stones" || cfg_.evaluation_mode == "material")
    {
        black_minus_white = evaluate_stones(state.board(), state.config().komi);
    }
    else
    {
        black_minus_white = evaluate_territory(state.board(), state.config().komi);
    }
    return (perspective == 1) ? black_minus_white : -black_minus_white;
}

void AlphaBeta::order_moves(const Board &board, int player, std::vector<int> &moves) const
{
    if (cfg_.move_ordering == "none")
        return;

    const int size = board.size();
    const int pass = board.pass_move();

    std::vector<std::pair<int, int>> scored;
    scored.reserve(moves.size());

    for (int m : moves)
    {
        if (m == pass)
        {
            scored.emplace_back(-1000, m);
            continue;
        }

        int r = m / size;
        int c = m % size;
        int dist = std::abs(2 * r - (size - 1)) + std::abs(2 * c - (size - 1));

        int enemy_adj = 0;
        int friendly_adj = 0;
        int empty_adj = 0;
        for (int nb : board.neighbors(m))
        {
            if (nb == -1)
                continue;
            int8_t v = board.at(nb);
            if (v == -player)
                enemy_adj++;
            else if (v == player)
                friendly_adj++;
            else
                empty_adj++;
        }

        int priority = -dist * 2 + enemy_adj * 6 + friendly_adj * 3 + empty_adj * 2;
        scored.emplace_back(priority, m);
    }

    const bool reverse = (cfg_.move_ordering == "reverse");
    std::sort(scored.begin(), scored.end(),
              [reverse](const std::pair<int, int> &a, const std::pair<int, int> &b)
              { return reverse ? (a.first < b.first) : (a.first > b.first); });

    for (size_t i = 0; i < scored.size(); ++i)
    {
        moves[i] = scored[i].second;
    }
}

double AlphaBeta::negamax(const Game &state, int depth, double alpha, double beta, int &nodes_visited) const
{
    nodes_visited++;

    if (state.is_terminal())
    {
        int w = state.winner();
        int player = state.current_player();
        if (w == player)
            return kTerminalWin + depth;
        if (w == -player)
            return -kTerminalWin - depth;
        return 0.0;
    }

    if (depth <= 0)
    {
        return evaluate(state, state.current_player());
    }

    std::vector<int> moves = state.legal_moves();
    if (moves.empty())
    {
        return evaluate(state, state.current_player());
    }

    order_moves(state.board(), state.current_player(), moves);

    double best_score = -kInf;
    for (int move : moves)
    {
        Game next = state;
        if (!next.step(move))
            continue;

        double score = -negamax(next, depth - 1, -beta, -alpha, nodes_visited);
        if (score > best_score)
            best_score = score;
        if (best_score > alpha)
            alpha = best_score;
        if (alpha >= beta)
            break; // Alpha-beta cutoff
    }

    return (best_score > -kInf) ? best_score : evaluate(state, state.current_player());
}

MoveResult AlphaBeta::select_move(const Game &root_game)
{
    auto start_time = std::chrono::steady_clock::now();

    MoveResult res;
    int nodes_visited = 0;

    if (root_game.is_terminal())
    {
        auto end_time = std::chrono::steady_clock::now();
        res.move = root_game.board().pass_move();
        res.value_estimate = negamax(root_game, 0, -kInf, kInf, nodes_visited);
        res.iterations = nodes_visited;
        res.time_ms = std::chrono::duration<double, std::milli>(end_time - start_time).count();
        return res;
    }

    std::vector<int> moves = root_game.legal_moves();
    order_moves(root_game.board(), root_game.current_player(), moves);

    int search_depth = std::max(1, cfg_.max_depth);
    int best_move = root_game.board().pass_move();
    double best_score = -kInf;
    double alpha = -kInf;
    double beta = kInf;

    nodes_visited++; // Count root node

    for (int move : moves)
    {
        Game next = root_game;
        if (!next.step(move))
            continue;

        double score = -negamax(next, search_depth - 1, -beta, -alpha, nodes_visited);
        if (score > best_score)
        {
            best_score = score;
            best_move = move;
        }
        if (best_score > alpha)
        {
            alpha = best_score;
        }
    }

    auto end_time = std::chrono::steady_clock::now();
    res.move = best_move;
    res.value_estimate = (best_score > -kInf) ? best_score : 0.0;
    res.iterations = nodes_visited;
    res.time_ms = std::chrono::duration<double, std::milli>(end_time - start_time).count();
    return res;
}