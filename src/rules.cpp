#include "rules.h"

namespace
{
    std::vector<int> find_group(const Board &board, int start, std::vector<int> &borders)
    {
        std::vector<bool> seen(board.num_cells(), false);
        std::vector<int> group = {start};
        seen[start] = true;
        borders.clear();

        for (size_t i = 0; i < group.size(); ++i)
        {
            for (int nb : board.neighbors(group[i]))
            {
                if (nb == -1 || seen[nb])
                    continue;
                seen[nb] = true;
                if (board.at(nb) == board.at(start))
                    group.push_back(nb);
                else
                    borders.push_back(nb);
            }
        }
        return group;
    }

    int count_liberties(const Board &board, const std::vector<int> &borders)
    {
        int liberties = 0;
        for (int p : borders)
            if (board.at(p) == 0)
                liberties++;
        return liberties;
    }

    void remove_group(Board &board, const std::vector<int> &group)
    {
        for (int p : group)
            board.set(p, 0);
    }
} // namespace

namespace Rules
{

    std::vector<int> get_legal_moves(const Board &board, int player, const GameConfig &cfg, int ko_point)
    {
        std::vector<int> moves;
        for (int i = 0; i < board.num_cells(); ++i)
        {
            Board copy = board;
            int ko = ko_point;
            if (apply_move(copy, i, player, cfg, ko))
                moves.push_back(i);
        }
        moves.push_back(board.pass_move());
        return moves;
    }

    bool apply_move(Board &board, int move, int player, const GameConfig &cfg, int &ko_point)
    {
        if (move == board.pass_move())
        {
            ko_point = -1;
            return true;
        }
        if (move < 0 || move >= board.num_cells() || board.at(move) != 0 || move == ko_point)
            return false;

        Board next = board;
        next.set(move, static_cast<int8_t>(player));
        std::vector<int> borders;

        // 1. Capture adjacent enemy groups that have no liberties left
        int captured = 0;
        int captured_point = -1;
        for (int nb : next.neighbors(move))
        {
            if (nb == -1 || next.at(nb) != -player)
                continue;
            std::vector<int> group = find_group(next, nb, borders);
            if (count_liberties(next, borders) == 0)
            {
                captured += static_cast<int>(group.size());
                captured_point = nb;
                remove_group(next, group);
            }
        }

        // 2. Suicide: our own group has no liberties
        std::vector<int> own = find_group(next, move, borders);
        int liberties = count_liberties(next, borders);
        if (liberties == 0)
        {
            if (!cfg.allow_suicide)
                return false;
            remove_group(next, own);
        }

        // 3. Simple ko: a lone stone captured one stone and can be retaken at once
        bool is_ko = captured == 1 && own.size() == 1 && liberties == 1;
        ko_point = is_ko ? captured_point : -1;

        board = next;
        return true;
    }

    bool is_eye(const Board &board, int point, int player)
    {
        if (board.at(point) != 0)
            return false;
        for (int nb : board.neighbors(point))
            if (nb != -1 && board.at(nb) != player)
                return false;

        // Diagonals: an eye is false if the enemy holds 2 of them (1 on the edge)
        int size = board.size();
        int enemy = 0;
        bool on_edge = false;
        for (int dr : {-1, 1})
        {
            for (int dc : {-1, 1})
            {
                int r = point / size + dr;
                int c = point % size + dc;
                if (r < 0 || r >= size || c < 0 || c >= size)
                    on_edge = true;
                else if (board.at(r * size + c) == -player)
                    enemy++;
            }
        }
        return enemy < (on_edge ? 1 : 2);
    }

    // Area (Tromp-Taylor) scoring: stones plus empty regions touching only one color
    int compute_winner(const Board &board, double komi)
    {
        double black = 0.0;
        double white = komi;
        std::vector<bool> counted(board.num_cells(), false);
        std::vector<int> borders;

        for (int i = 0; i < board.num_cells(); ++i)
        {
            if (board.at(i) == 1)
                black += 1.0;
            else if (board.at(i) == -1)
                white += 1.0;
            else if (!counted[i])
            {
                std::vector<int> region = find_group(board, i, borders);
                bool touches_black = false;
                bool touches_white = false;
                for (int p : borders)
                {
                    if (board.at(p) == 1)
                        touches_black = true;
                    else
                        touches_white = true;
                }
                for (int p : region)
                    counted[p] = true;
                if (touches_black && !touches_white)
                    black += region.size();
                else if (touches_white && !touches_black)
                    white += region.size();
            }
        }

        if (black > white)
            return 1;
        if (white > black)
            return -1;
        return 0;
    }

} // namespace Rules
