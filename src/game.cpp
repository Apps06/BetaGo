#include "game.h"
#include "rules.h"

Game::Game(const GameConfig &cfg) : cfg_(cfg), board_(cfg.board_size) {}

std::vector<int> Game::legal_moves() const
{
    return Rules::get_legal_moves(board_, current_player_, cfg_, ko_point_);
}

bool Game::step(int move)
{
    if (!Rules::apply_move(board_, move, current_player_, cfg_, ko_point_))
        return false;
    if (move == board_.pass_move())
        consecutive_passes_++;
    else
        consecutive_passes_ = 0;
    move_count_++;
    current_player_ = -current_player_;
    return true;
}

bool Game::is_terminal() const
{
    return consecutive_passes_ >= 2 || move_count_ >= cfg_.max_moves;
}

int Game::winner() const
{
    return Rules::compute_winner(board_, cfg_.komi);
}

int Game::rollout(std::mt19937_64 &rng, int rollout_limit, std::vector<int> *played_moves) const
{
    Game sim = *this;
    int steps = 0;
    while (!sim.is_terminal() && steps < rollout_limit)
    {
        // Candidates: empty points that are not our own eyes
        std::vector<int> moves;
        for (int i = 0; i < sim.board_.num_cells(); ++i)
            if (sim.board_.at(i) == 0 && !Rules::is_eye(sim.board_, i, sim.current_player_))
                moves.push_back(i);

        // Try random candidates until one is legal; pass only if none is
        int chosen = sim.board_.pass_move();
        while (!moves.empty())
        {
            std::uniform_int_distribution<size_t> dist(0, moves.size() - 1);
            size_t pick = dist(rng);
            if (sim.step(moves[pick]))
            {
                chosen = moves[pick];
                break;
            }
            moves[pick] = moves.back();
            moves.pop_back();
        }
        if (chosen == sim.board_.pass_move())
            sim.step(chosen);

        if (played_moves)
            played_moves->push_back(chosen);
        steps++;
    }
    return sim.winner();
}