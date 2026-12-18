// include/alpha_beta.h
#pragma once
#include "config.h"
#include "game.h"
#include <vector>

class AlphaBeta
{
public:
    explicit AlphaBeta(const AlphaBetaConfig &cfg);
    MoveResult select_move(const Game &root_game);

private:
    AlphaBetaConfig cfg_;

    double negamax(const Game &state, int depth, double alpha, double beta, int &nodes_visited) const;
    double evaluate(const Game &state, int perspective) const;
    double evaluate_territory(const Board &board, double komi) const;
    double evaluate_stones(const Board &board, double komi) const;
    void order_moves(const Board &board, int player, std::vector<int> &moves) const;
};