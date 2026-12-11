#include "config.h"
#include "game.h"
#include "mcts_uct.h"
#include <exception>
#include <iostream>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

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
        std::string config_path = (argc > 1) ? argv[1] : "config/config.json";
        Config cfg = Config::load_from_file(resolve_config_path(argc, argv));

        Game game(cfg.game);
        MCTS_UCT uct(cfg.mcts);

        std::cout << "Running " << cfg.active_algorithm << " on "
                  << cfg.game.board_size << "x" << cfg.game.board_size << " board...\n";

        MoveResult res = uct.select_move(game);
        game.step(res.move);

        std::cout << "Selected move: " << res.move
                  << " | Value est: " << res.value_estimate
                  << " | Time: " << res.time_ms << " ms\n";
        game.board().print();
    }
    catch (const std::exception &e)
    {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}