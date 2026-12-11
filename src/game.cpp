#include "game.h"
#include "rules.h"

Game::Game(const GameConfig &cfg) : cfg_(cfg), board_(cfg.board_size) {}

std::vector<int> Game::legal_moves() const
{
    return Rules::get_legal_moves(board_, current_player_, cfg_);
}

bool Game::step(int move)
{
    if (move == board_.pass_move())
    {
        consecutive_passes_++;
    }
    else
    {
        if (!Rules::apply_move(board_, move, current_player_, cfg_))
            return false;
        consecutive_passes_ = 0;
    }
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
        auto moves = sim.legal_moves();
        std::uniform_int_distribution<size_t> dist(0, moves.size() - 1);
        int chosen = moves[dist(rng)];
        if (played_moves)
            played_moves->push_back(chosen);
        sim.step(chosen);
        steps++;
    }
    return sim.winner();
}