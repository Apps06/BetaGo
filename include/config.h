#pragma once
#include <cstdint>
#include <string>

using namespace std;

struct GameConfig
{
    int board_size = 5;
    double komi = 0.0;
    int max_moves = 100;
    bool allow_suicide = false;
};

struct MCTSConfig
{
    int iterations = 10000;
    int rollout_limit = 100;
    double exploration_constant = 1.414;
    uint64_t random_seed = 42;
};

struct RaveConfig
{
    bool enabled = true;
    double equivalence_parameter = 300.0;
    int initial_amaf_visits = 0;
};

struct AlphaBetaConfig
{
    int max_depth = 5;
    string evaluation_mode = "territory";
    string move_ordering = "heuristic"; // "heuristic", "none", or "reverse"
};

struct Config
{
    GameConfig game;
    string active_algorithm = "mcts_uct";
    MCTSConfig mcts;
    RaveConfig rave;
    AlphaBetaConfig alpha_beta;

    static Config load_from_file(const std::string &path);
};