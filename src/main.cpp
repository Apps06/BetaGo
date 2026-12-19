#include "alpha_beta.h"
#include "config.h"
#include "game.h"
#include "mcts.h"
#include "mcts_rave.h"
#include "mcts_uct.h"
#include "server.h"
#include <exception>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <vector>

namespace fs = std::filesystem;

static MoveResult run_algorithm(const std::string &algo, const Config &cfg, const Game &game)
{
    if (algo == "mcts_rave")
        return MCTS_RAVE(cfg.mcts, cfg.rave).select_move(game);
    if (algo == "mcts_uct")
        return MCTS_UCT(cfg.mcts).select_move(game);
    if (algo == "mcts")
        return MCTS(cfg.mcts).select_move(game);
    if (algo == "alpha_beta")
        return AlphaBeta(cfg.alpha_beta).select_move(game);
    throw std::runtime_error("Unknown algorithm: " + algo);
}

static void print_json_array(const std::vector<int> &arr)
{
    std::cout << '[';
    for (size_t i = 0; i < arr.size(); ++i)
    {
        if (i > 0)
            std::cout << ',';
        std::cout << arr[i];
    }
    std::cout << ']';
}

static int run_web_mode()
{
    Config cfg;
    std::string algo;
    int allow_suicide = 0;
    int num_history = 0;

    if (!(std::cin >> cfg.game.board_size >> cfg.game.komi >> cfg.game.max_moves >> allow_suicide))
    {
        std::cout << "{\"ok\":false,\"error\":\"Invalid game config input\"}\n";
        return 1;
    }
    cfg.game.allow_suicide = (allow_suicide != 0);

    if (!(std::cin >> algo >> cfg.mcts.iterations >> cfg.mcts.rollout_limit >>
          cfg.mcts.exploration_constant >> cfg.mcts.random_seed >>
          cfg.rave.equivalence_parameter >> cfg.alpha_beta.max_depth >>
          cfg.alpha_beta.evaluation_mode >> num_history))
    {
        std::cout << "{\"ok\":false,\"error\":\"Invalid algorithm config input\"}\n";
        return 1;
    }

    Game game(cfg.game);
    for (int i = 0; i < num_history; ++i)
    {
        int m = -1;
        if (!(std::cin >> m) || !game.step(m))
        {
            std::cout << "{\"ok\":false,\"error\":\"Invalid move in history\"}\n";
            return 1;
        }
    }

    MoveResult res;
    bool move_ok = true;
    if (algo == "info")
    {
        res.move = -1;
    }
    else if (algo == "human")
    {
        int candidate = -1;
        if (!(std::cin >> candidate) || game.is_terminal() || !game.step(candidate))
        {
            move_ok = false;
        }
        res.move = candidate;
    }
    else
    {
        if (!game.is_terminal())
        {
            res = run_algorithm(algo, cfg, game);
            game.step(res.move);
        }
        else
        {
            res.move = game.board().pass_move();
        }
    }

    if (!move_ok)
    {
        std::cout << "{\"ok\":false,\"error\":\"Illegal move\"}\n";
        return 0;
    }

    std::vector<int> cells(game.board().num_cells());
    for (int i = 0; i < game.board().num_cells(); ++i)
        cells[i] = game.board().at(i);

    std::vector<int> legal = game.is_terminal() ? std::vector<int>{} : game.legal_moves();

    std::cout << "{\"ok\":true"
              << ",\"move\":" << res.move
              << ",\"value_estimate\":" << res.value_estimate
              << ",\"time_ms\":" << res.time_ms
              << ",\"iterations\":" << res.iterations
              << ",\"board_size\":" << game.board().size()
              << ",\"current_player\":" << game.current_player()
              << ",\"is_terminal\":" << (game.is_terminal() ? "true" : "false")
              << ",\"winner\":" << (game.is_terminal() ? game.winner() : 0)
              << ",\"pass_move\":" << game.board().pass_move()
              << ",\"board\":";
    print_json_array(cells);
    std::cout << ",\"legal_moves\":";
    print_json_array(legal);
    std::cout << "}\n";
    return 0;
}

static int run_sim_mode()
{
    Config cfg;
    int allow_suicide = 0;
    std::string algo_a, algo_b;
    int num_games = 0;
    int swap_colors = 1;

    if (!(std::cin >> cfg.game.board_size >> cfg.game.komi >> cfg.game.max_moves >> allow_suicide))
    {
        std::cout << "{\"ok\":false,\"error\":\"Invalid game config\"}\n";
        return 1;
    }
    cfg.game.allow_suicide = (allow_suicide != 0);

    if (!(std::cin >> algo_a >> algo_b >> num_games >> swap_colors >>
          cfg.mcts.iterations >> cfg.mcts.rollout_limit >>
          cfg.mcts.exploration_constant >> cfg.mcts.random_seed >>
          cfg.rave.equivalence_parameter >> cfg.alpha_beta.max_depth >>
          cfg.alpha_beta.evaluation_mode))
    {
        std::cout << "{\"ok\":false,\"error\":\"Invalid sim config\"}\n";
        return 1;
    }

    auto t0 = std::chrono::steady_clock::now();
    int a_wins = 0, b_wins = 0, draws = 0;
    int total_moves = 0;

    for (int g = 0; g < num_games; ++g)
    {
        bool swapped = (swap_colors != 0) && (g % 2 == 1);
        const std::string &black_algo = swapped ? algo_b : algo_a;
        const std::string &white_algo = swapped ? algo_a : algo_b;

        Config gcfg = cfg;
        gcfg.mcts.random_seed = cfg.mcts.random_seed + static_cast<uint64_t>(g) * 1315423911ULL;

        Game game(gcfg.game);
        int moves_in_game = 0;
        while (!game.is_terminal())
        {
            const std::string &active = (game.current_player() == 1) ? black_algo : white_algo;
            MoveResult res = run_algorithm(active, gcfg, game);
            if (!game.step(res.move))
                game.step(game.board().pass_move());
            moves_in_game++;
        }
        total_moves += moves_in_game;
        int w = game.winner();
        if (w == 0)
        {
            draws++;
        }
        else if ((w == 1 && !swapped) || (w == -1 && swapped))
        {
            a_wins++;
        }
        else
        {
            b_wins++;
        }
    }

    double elapsed_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    double avg_moves = (num_games > 0) ? static_cast<double>(total_moves) / num_games : 0.0;

    std::cout << "{\"ok\":true"
              << ",\"games\":" << num_games
              << ",\"algo_a\":\"" << algo_a << "\""
              << ",\"algo_b\":\"" << algo_b << "\""
              << ",\"algo_a_wins\":" << a_wins
              << ",\"algo_b_wins\":" << b_wins
              << ",\"draws\":" << draws
              << ",\"avg_moves\":" << avg_moves
              << ",\"total_time_ms\":" << elapsed_ms
              << "}\n";
    return 0;
}

std::string resolve_config_path(int argc, char *argv[])
{
    if (argc > 1)
        return argv[1];
    for (const auto &candidate : {"config/config.json", "../config/config.json", "../BetaGo/config/config.json"})
    {
        if (fs::exists(candidate))
            return candidate;
    }
    return "config/config.json";
}

int main(int argc, char *argv[])
{
    try
    {
        if (argc > 1 && std::string(argv[1]) == "--serve")
        {
            int port = (argc > 2) ? std::stoi(argv[2]) : 8765;
            return run_http_server(port);
        }
        if (argc > 1 && std::string(argv[1]) == "--web")
            return run_web_mode();
        if (argc > 1 && std::string(argv[1]) == "--sim")
            return run_sim_mode();
        // std::string config_path = (argc > 1) ? argv[1] : "config/config.json";
        // Config cfg = Config::load_from_file(resolve_config_path(argc, argv));

        // Game game(cfg.game);
        // MCTS_UCT uct(cfg.mcts);

        // std::cout << "Running " << cfg.active_algorithm << " on "
        //           << cfg.game.board_size << "x" << cfg.game.board_size << " board...\n";

        // MoveResult res = uct.select_move(game);
        // game.step(res.move);

        // std::cout << "Selected move: " << res.move
        //           << " | Value est: " << res.value_estimate
        //           << " | Time: " << res.time_ms << " ms\n";
        // game.board().print();

        Config cfg = Config::load_from_file(resolve_config_path(argc, argv));
        Game game(cfg.game);

        MCTS_UCT black_agent(cfg.mcts);
        MCTS_UCT white_agent(cfg.mcts); // Swap with MCTS, MCTS_RAVE, or AlphaBeta later

        MoveResult res;
        if (cfg.active_algorithm == "mcts_rave")
            res = MCTS_RAVE(cfg.mcts, cfg.rave).select_move(game);
        else if (cfg.active_algorithm == "mcts_uct")
            res = MCTS_UCT(cfg.mcts).select_move(game);
        else if (cfg.active_algorithm == "mcts")
            res = MCTS(cfg.mcts).select_move(game);
        else if (cfg.active_algorithm == "alpha_beta")
            res = AlphaBeta(cfg.alpha_beta).select_move(game);
        else
            throw std::runtime_error("Unknown algorithm: " + cfg.active_algorithm);
        game.step(res.move);

        game.board().print();
        std::cout << "Winner: " << game.winner() << " (1=Black, -1=White, 0=Draw)\n";
    }
    catch (const std::exception &e)
    {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}