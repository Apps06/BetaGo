#include "rules.h"

namespace Rules
{

    std::vector<int> get_legal_moves(const Board &board, int /*player*/, const GameConfig & /*cfg*/)
    {
        std::vector<int> moves;
        moves.reserve(board.num_cells() + 1);
        for (int i = 0; i < board.num_cells(); ++i)
        {
            if (board.at(i) == 0)
            {
                // TODO (Phase 2): Filter out suicide (unless allow_suicide) and Ko moves
                moves.push_back(i);
            }
        }
        moves.push_back(board.pass_move());
        return moves;
    }

    bool apply_move(Board &board, int move, int player, const GameConfig & /*cfg*/)
    {
        if (move == board.pass_move())
            return true;
        if (move < 0 || move >= board.num_cells() || board.at(move) != 0)
            return false;

        board.set(move, static_cast<int8_t>(player));

        // TODO (Phase 2):
        // 1. BFS adjacent enemy groups; if 0 liberties, remove them.
        // 2. BFS own group at `move`; if 0 liberties and !cfg.allow_suicide, revert & return false.
        return true;
    }

    int compute_winner(const Board &board, double komi)
    {
        double black = 0.0;
        double white = komi;
        for (int i = 0; i < board.num_cells(); ++i)
        {
            if (board.at(i) == 1)
                black += 1.0;
            else if (board.at(i) == -1)
                white += 1.0;
        }
        // TODO (Phase 2): Flood-fill empty regions for surrounded territory (Tromp-Taylor)
        if (black > white)
            return 1;
        if (white > black)
            return -1;
        return 0;
    }

} // namespace Rules