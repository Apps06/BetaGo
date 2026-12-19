// src/benchmark.cpp
// Comprehensive benchmark & stress-test suite for BetaGo (5x5 Go):
//   1. Scaling across 5 problem sizes (differing search depths & budgets)
//   2. Head-to-head round-robin matchups (color-swapped)
//   3. Stress Test A: Insane hyperparameters (timing + win-rate impact)
//   4. Stress Test B: Poor initialization (reversed/no ordering, seed variance, adversarial boards)
// Writes raw CSV data to results/benchmark_results.csv and prints summary tables.

#include "alpha_beta.h"
#include "config.h"
#include "game.h"
#include "mcts_rave.h"
#include "mcts_uct.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{
    struct Stats
    {
        double mean = 0.0;
        double stdev = 0.0;
        double min_v = 0.0;
        double max_v = 0.0;
    };

    Stats compute_stats(const std::vector<double> &vals)
    {
        Stats s;
        if (vals.empty())
            return s;
        s.min_v = *std::min_element(vals.begin(), vals.end());
        s.max_v = *std::max_element(vals.begin(), vals.end());
        s.mean = std::accumulate(vals.begin(), vals.end(), 0.0) / static_cast<double>(vals.size());
        double sq = 0.0;
        for (double v : vals)
            sq += (v - s.mean) * (v - s.mean);
        s.stdev = (vals.size() > 1) ? std::sqrt(sq / static_cast<double>(vals.size() - 1)) : 0.0;
        return s;
    }

    std::string move_str(int move, int size)
    {
        if (move == size * size)
            return "PASS";
        if (move < 0 || move > size * size)
            return "INVALID";
        return "(" + std::to_string(move / size) + "," + std::to_string(move % size) + ")";
    }

    Game build_state(const GameConfig &cfg, const std::vector<int> &moves)
    {
        Game g(cfg);
        for (int m : moves)
        {
            if (!g.step(m))
            {
                std::cerr << "Warning: failed to apply setup move " << m << "\n";
            }
        }
        return g;
    }

    Game build_lopsided_white_handicap(const GameConfig &cfg, const std::vector<int> &white_stones)
    {
        Game g(cfg);
        const int pass = g.board().pass_move();
        for (int m : white_stones)
        {
            g.step(pass); // Black passes (consecutive_passes = 1)
            g.step(m);    // White plays (resets consecutive_passes = 0)
        }
        return g; // Black to move, facing 6 White stones
    }

    struct NamedState
    {
        std::string name;
        Game game;
    };

    struct MatchSummary
    {
        int wins_a = 0;
        int wins_b = 0;
        int draws = 0;
        double avg_time_a_ms = 0.0;
        double avg_time_b_ms = 0.0;
        int moves_a = 0;
        int moves_b = 0;
    };

    using AgentFn = std::function<MoveResult(const Game &, uint64_t)>;

    MatchSummary play_match(const GameConfig &gcfg,
                            const AgentFn &agent_a,
                            const AgentFn &agent_b,
                            int games_per_color)
    {
        MatchSummary sum;
        double total_ms_a = 0.0;
        double total_ms_b = 0.0;

        for (int color_swap = 0; color_swap < 2; ++color_swap)
        {
            // color_swap == 0: A is Black (1), B is White (-1)
            // color_swap == 1: B is Black (1), A is White (-1)
            for (int gidx = 0; gidx < games_per_color; ++gidx)
            {
                Game game(gcfg);
                uint64_t seed_base = static_cast<uint64_t>(1000 * color_swap + 37 * gidx + 11);
                int ply = 0;
                while (!game.is_terminal())
                {
                    bool a_turn = (color_swap == 0) ? (game.current_player() == 1)
                                                    : (game.current_player() == -1);
                    MoveResult res = a_turn ? agent_a(game, seed_base + ply)
                                            : agent_b(game, seed_base + ply + 50000);
                    if (a_turn)
                    {
                        total_ms_a += res.time_ms;
                        sum.moves_a++;
                    }
                    else
                    {
                        total_ms_b += res.time_ms;
                        sum.moves_b++;
                    }
                    if (!game.step(res.move))
                        game.step(game.board().pass_move());
                    ply++;
                }
                int w = game.winner();
                int a_color = (color_swap == 0) ? 1 : -1;
                if (w == a_color)
                    sum.wins_a++;
                else if (w == -a_color)
                    sum.wins_b++;
                else
                    sum.draws++;
            }
        }

        sum.avg_time_a_ms = (sum.moves_a > 0) ? total_ms_a / sum.moves_a : 0.0;
        sum.avg_time_b_ms = (sum.moves_b > 0) ? total_ms_b / sum.moves_b : 0.0;
        return sum;
    }

    void write_csv_row(std::ofstream &csv,
                       const std::string &experiment,
                       const std::string &algorithm,
                       const std::string &param_name,
                       const std::string &param_value,
                       const std::string &state_name,
                       int trial,
                       int move,
                       double value_est,
                       int nodes_or_iters,
                       double time_ms)
    {
        csv << experiment << ','
            << algorithm << ','
            << param_name << ','
            << param_value << ','
            << state_name << ','
            << trial << ','
            << move << ','
            << std::fixed << std::setprecision(4) << value_est << ','
            << nodes_or_iters << ','
            << std::fixed << std::setprecision(4) << time_ms << '\n';
    }
} // namespace

int main()
{
    fs::create_directories("results");
    std::ofstream csv("results/benchmark_results.csv");
    csv << "experiment,algorithm,param_name,param_value,board_state,trial,move,value_est,nodes_or_iters,time_ms\n";

    GameConfig base_game;
    base_game.board_size = 5;
    base_game.komi = 2.5;
    base_game.max_moves = 60;
    base_game.allow_suicide = false;

    // 4 canonical 5x5 test states
    std::vector<NamedState> states = {
        {"Empty", build_state(base_game, {})},
        {"Early", build_state(base_game, {12, 6, 7, 11})},
        {"Midgame", build_state(base_game, {12, 6, 7, 11, 17, 16, 13, 8, 2, 1})},
        {"Endgame", build_state(base_game, {12, 6, 7, 11, 17, 16, 13, 8, 2, 1, 18, 15, 22, 21, 9, 5})}};

    std::cout << "====================================================================\n";
    std::cout << "  BetaGo 5x5 Benchmark & Stress-Test Suite\n";
    std::cout << "====================================================================\n\n";

    // =========================================================================
    // EXPERIMENT 1A: Alpha-Beta Scaling Across 5 Search Depths (d = 1..5)
    // =========================================================================
    std::cout << "[EXP 1A] Alpha-Beta Timing Across 5 Search Depths (d = 1..5, 3 trials)\n";
    std::cout << std::left << std::setw(10) << "State"
              << std::setw(7) << "Depth"
              << std::setw(12) << "Nodes"
              << std::setw(10) << "b_eff"
              << std::setw(14) << "Mean(ms)"
              << std::setw(12) << "Std(ms)"
              << std::setw(10) << "Move"
              << "ValEst\n";
    std::cout << std::string(82, '-') << '\n';

    const std::vector<int> ab_depths = {1, 2, 3, 4, 5};
    for (const auto &st : states)
    {
        for (int d : ab_depths)
        {
            AlphaBetaConfig ab_cfg;
            ab_cfg.max_depth = d;
            ab_cfg.evaluation_mode = "territory";
            ab_cfg.move_ordering = "heuristic";

            // 1 warmup run
            {
                AlphaBeta ab(ab_cfg);
                (void)ab.select_move(st.game);
            }

            std::vector<double> times;
            MoveResult last;
            for (int t = 1; t <= 3; ++t)
            {
                AlphaBeta ab(ab_cfg);
                last = ab.select_move(st.game);
                times.push_back(last.time_ms);
                write_csv_row(csv, "depth_scaling", "alpha_beta", "max_depth",
                              std::to_string(d), st.name, t, last.move,
                              last.value_estimate, last.iterations, last.time_ms);
            }
            Stats ts = compute_stats(times);
            double b_eff = std::pow(static_cast<double>(std::max(1, last.iterations)), 1.0 / d);
            std::cout << std::left << std::setw(10) << st.name
                      << std::setw(7) << d
                      << std::setw(12) << last.iterations
                      << std::setw(10) << std::fixed << std::setprecision(2) << b_eff
                      << std::setw(14) << std::setprecision(3) << ts.mean
                      << std::setw(12) << std::setprecision(3) << ts.stdev
                      << std::setw(10) << move_str(last.move, 5)
                      << std::setprecision(2) << last.value_estimate << '\n';
        }
    }
    std::cout << '\n';

    // =========================================================================
    // EXPERIMENT 1B: MCTS-UCT & MCTS-RAVE Scaling Across 5 Rollout Depths
    // =========================================================================
    std::cout << "[EXP 1B] MCTS-UCT vs MCTS-RAVE Across 5 Rollout Depths (I = 2000, Midgame, 3 trials)\n";
    std::cout << std::left << std::setw(12) << "Algorithm"
              << std::setw(10) << "RollDepth"
              << std::setw(14) << "Mean(ms)"
              << std::setw(12) << "Std(ms)"
              << std::setw(12) << "us/iter"
              << std::setw(10) << "Move"
              << "ValEst\n";
    std::cout << std::string(78, '-') << '\n';

    const std::vector<int> rollout_depths = {10, 25, 50, 100, 200};
    const Game &mid_game = states[2].game;
    for (const std::string alg : {"mcts_uct", "mcts_rave"})
    {
        for (int rl : rollout_depths)
        {
            MCTSConfig mcfg;
            mcfg.iterations = 2000;
            mcfg.rollout_limit = rl;
            mcfg.exploration_constant = 1.414;
            RaveConfig rcfg;
            rcfg.enabled = true;
            rcfg.equivalence_parameter = 300.0;
            rcfg.initial_amaf_visits = 0;

            std::vector<double> times;
            MoveResult last;
            for (int t = 1; t <= 3; ++t)
            {
                mcfg.random_seed = 42 + t;
                if (alg == "mcts_uct")
                    last = MCTS_UCT(mcfg).select_move(mid_game);
                else
                    last = MCTS_RAVE(mcfg, rcfg).select_move(mid_game);
                times.push_back(last.time_ms);
                write_csv_row(csv, "rollout_depth_scaling", alg, "rollout_limit",
                              std::to_string(rl), "Midgame", t, last.move,
                              last.value_estimate, last.iterations, last.time_ms);
            }
            Stats ts = compute_stats(times);
            double us_per_iter = (ts.mean * 1000.0) / mcfg.iterations;
            std::cout << std::left << std::setw(12) << alg
                      << std::setw(10) << rl
                      << std::setw(14) << std::fixed << std::setprecision(3) << ts.mean
                      << std::setw(12) << std::setprecision(3) << ts.stdev
                      << std::setw(12) << std::setprecision(2) << us_per_iter
                      << std::setw(10) << move_str(last.move, 5)
                      << std::setprecision(3) << last.value_estimate << '\n';
        }
    }
    std::cout << '\n';

    // =========================================================================
    // EXPERIMENT 1C: MCTS-UCT & MCTS-RAVE Scaling Across 5 Iteration Budgets
    // =========================================================================
    std::cout << "[EXP 1C] MCTS-UCT vs MCTS-RAVE Across 5 Iteration Budgets (L = 100, Midgame, 3 trials)\n";
    std::cout << std::left << std::setw(12) << "Algorithm"
              << std::setw(10) << "Iters"
              << std::setw(14) << "Mean(ms)"
              << std::setw(12) << "Std(ms)"
              << std::setw(12) << "us/iter"
              << std::setw(10) << "Move"
              << "ValEst\n";
    std::cout << std::string(78, '-') << '\n';

    const std::vector<int> iter_budgets = {100, 500, 2000, 10000, 50000};
    for (const std::string alg : {"mcts_uct", "mcts_rave"})
    {
        for (int it : iter_budgets)
        {
            MCTSConfig mcfg;
            mcfg.iterations = it;
            mcfg.rollout_limit = 100;
            mcfg.exploration_constant = 1.414;
            RaveConfig rcfg;
            rcfg.enabled = true;
            rcfg.equivalence_parameter = 300.0;
            rcfg.initial_amaf_visits = 0;

            std::vector<double> times;
            MoveResult last;
            for (int t = 1; t <= 3; ++t)
            {
                mcfg.random_seed = 100 + t;
                if (alg == "mcts_uct")
                    last = MCTS_UCT(mcfg).select_move(mid_game);
                else
                    last = MCTS_RAVE(mcfg, rcfg).select_move(mid_game);
                times.push_back(last.time_ms);
                write_csv_row(csv, "iteration_scaling", alg, "iterations",
                              std::to_string(it), "Midgame", t, last.move,
                              last.value_estimate, last.iterations, last.time_ms);
            }
            Stats ts = compute_stats(times);
            double us_per_iter = (ts.mean * 1000.0) / it;
            std::cout << std::left << std::setw(12) << alg
                      << std::setw(10) << it
                      << std::setw(14) << std::fixed << std::setprecision(3) << ts.mean
                      << std::setw(12) << std::setprecision(3) << ts.stdev
                      << std::setw(12) << std::setprecision(2) << us_per_iter
                      << std::setw(10) << move_str(last.move, 5)
                      << std::setprecision(3) << last.value_estimate << '\n';
        }
    }
    std::cout << '\n';

    // =========================================================================
    // EXPERIMENT 2: Head-to-Head Round-Robin (Color-Swapped, 10 games per pair)
    // =========================================================================
    std::cout << "[EXP 2] Head-to-Head Round-Robin (10 games/pair: 5 Black + 5 White, komi=2.5)\n" << std::flush;
    std::cout << std::left << std::setw(34) << "Matchup (A vs B)"
              << std::setw(10) << "A Wins"
              << std::setw(10) << "B Wins"
              << std::setw(8) << "Draws"
              << std::setw(10) << "A Win%"
              << std::setw(12) << "A ms/mv"
              << "B ms/mv\n";
    std::cout << std::string(94, '-') << '\n';

    auto make_ab = [](int depth, const std::string &mode = "territory", const std::string &ord = "heuristic") -> AgentFn
    {
        return [=](const Game &g, uint64_t)
        {
            AlphaBetaConfig c;
            c.max_depth = depth;
            c.evaluation_mode = mode;
            c.move_ordering = ord;
            return AlphaBeta(c).select_move(g);
        };
    };

    auto make_uct = [](int iters, double c_exp = 1.414, int rlim = 100) -> AgentFn
    {
        return [=](const Game &g, uint64_t seed)
        {
            MCTSConfig c;
            c.iterations = iters;
            c.exploration_constant = c_exp;
            c.rollout_limit = rlim;
            c.random_seed = seed;
            return MCTS_UCT(c).select_move(g);
        };
    };

    auto make_rave = [](int iters, double k = 300.0, int init_amaf = 0, double c_exp = 1.414, bool enabled = true) -> AgentFn
    {
        return [=](const Game &g, uint64_t seed)
        {
            MCTSConfig mc;
            mc.iterations = iters;
            mc.exploration_constant = c_exp;
            mc.rollout_limit = 100;
            mc.random_seed = seed;
            RaveConfig rc;
            rc.enabled = enabled;
            rc.equivalence_parameter = k;
            rc.initial_amaf_visits = init_amaf;
            return MCTS_RAVE(mc, rc).select_move(g);
        };
    };

    struct PairSpec
    {
        std::string label;
        AgentFn a;
        AgentFn b;
        int games_per_color;
    };

    std::vector<PairSpec> rr_pairs = {
        {"AlphaBeta(d=4) vs MCTS_UCT(500)", make_ab(4), make_uct(500), 5},
        {"AlphaBeta(d=4) vs MCTS_RAVE(500)", make_ab(4), make_rave(500), 5},
        {"MCTS_RAVE(500) vs MCTS_UCT(500)", make_rave(500), make_uct(500), 5}};

    for (const auto &p : rr_pairs)
    {
        MatchSummary ms = play_match(base_game, p.a, p.b, p.games_per_color);
        int total = ms.wins_a + ms.wins_b + ms.draws;
        double win_pct = 100.0 * (ms.wins_a + 0.5 * ms.draws) / std::max(1, total);
        std::cout << std::left << std::setw(34) << p.label
                  << std::setw(10) << ms.wins_a
                  << std::setw(10) << ms.wins_b
                  << std::setw(8) << ms.draws
                  << std::setw(10) << std::fixed << std::setprecision(1) << win_pct
                  << std::setw(12) << std::setprecision(2) << ms.avg_time_a_ms
                  << std::setprecision(2) << ms.avg_time_b_ms << '\n' << std::flush;
        write_csv_row(csv, "round_robin", p.label, "games", std::to_string(total),
                      "FullGame", 1, -1, win_pct, ms.wins_a, ms.avg_time_a_ms);
    }
    std::cout << '\n';

    // =========================================================================
    // EXPERIMENT 3: Stress Test A — Insane Hyperparameters
    // =========================================================================
    std::cout << "[EXP 3A] Stress Test: Insane Hyperparameters (Single-Move Latency & Behavior on Midgame)\n";
    std::cout << std::left << std::setw(12) << "Algorithm"
              << std::setw(28) << "Stress Case"
              << std::setw(12) << "Nodes/Iter"
              << std::setw(12) << "Time(ms)"
              << std::setw(10) << "Move"
              << "ValEst\n";
    std::cout << std::string(84, '-') << '\n';

    auto run_stress = [&](const std::string &alg, const std::string &label,
                          const std::string &pname, const std::string &pval,
                          const Game &g, const std::function<MoveResult()> &fn)
    {
        MoveResult r = fn();
        std::cout << std::left << std::setw(12) << alg
                  << std::setw(28) << label
                  << std::setw(12) << r.iterations
                  << std::setw(12) << std::fixed << std::setprecision(3) << r.time_ms
                  << std::setw(10) << move_str(r.move, g.board().size())
                  << std::setprecision(3) << r.value_estimate << '\n' << std::flush;
        write_csv_row(csv, "stress_hyperparams", alg, pname, pval, "Midgame", 1,
                      r.move, r.value_estimate, r.iterations, r.time_ms);
    };

    // Alpha-Beta extreme hyperparams
    run_stress("alpha_beta", "max_depth=-1 (degenerate)", "max_depth", "-1", mid_game, [&]
               { AlphaBetaConfig c; c.max_depth = -1; return AlphaBeta(c).select_move(mid_game); });
    run_stress("alpha_beta", "max_depth=0 (degenerate)", "max_depth", "0", mid_game, [&]
               { AlphaBetaConfig c; c.max_depth = 0; return AlphaBeta(c).select_move(mid_game); });
    run_stress("alpha_beta", "max_depth=6 (extreme depth)", "max_depth", "6", mid_game, [&]
               { AlphaBetaConfig c; c.max_depth = 6; return AlphaBeta(c).select_move(mid_game); });
    run_stress("alpha_beta", "eval=stones (d=4)", "evaluation_mode", "stones", mid_game, [&]
               { AlphaBetaConfig c; c.max_depth = 4; c.evaluation_mode = "stones"; return AlphaBeta(c).select_move(mid_game); });
    {
        GameConfig g_komi = base_game;
        g_komi.komi = 100.0;
        Game mid_komi = build_state(g_komi, {12, 6, 7, 11, 17, 16, 13, 8, 2, 1});
        run_stress("alpha_beta", "komi=100.0 (extreme, d=4)", "komi", "100.0", mid_komi, [&]
                   { AlphaBetaConfig c; c.max_depth = 4; return AlphaBeta(c).select_move(mid_komi); });
    }

    // MCTS-UCT extreme hyperparams
    run_stress("mcts_uct", "C=0.0 (pure greedy, I=2k)", "exploration_constant", "0.0", mid_game, [&]
               { MCTSConfig c; c.iterations = 2000; c.exploration_constant = 0.0; return MCTS_UCT(c).select_move(mid_game); });
    run_stress("mcts_uct", "C=100.0 (pure random, I=2k)", "exploration_constant", "100.0", mid_game, [&]
               { MCTSConfig c; c.iterations = 2000; c.exploration_constant = 100.0; return MCTS_UCT(c).select_move(mid_game); });
    run_stress("mcts_uct", "I=10 (starved)", "iterations", "10", mid_game, [&]
               { MCTSConfig c; c.iterations = 10; return MCTS_UCT(c).select_move(mid_game); });
    run_stress("mcts_uct", "I=100000 (massive)", "iterations", "100000", mid_game, [&]
               { MCTSConfig c; c.iterations = 100000; return MCTS_UCT(c).select_move(mid_game); });
    run_stress("mcts_uct", "rollout_limit=1 (truncated)", "rollout_limit", "1", mid_game, [&]
               { MCTSConfig c; c.iterations = 2000; c.rollout_limit = 1; return MCTS_UCT(c).select_move(mid_game); });
    run_stress("mcts_uct", "rollout_limit=1000 (huge)", "rollout_limit", "1000", mid_game, [&]
               { MCTSConfig c; c.iterations = 2000; c.rollout_limit = 1000; return MCTS_UCT(c).select_move(mid_game); });

    // MCTS-RAVE extreme hyperparams
    run_stress("mcts_rave", "k=0 (RAVE off, I=2k)", "equivalence_parameter", "0", mid_game, [&]
               { MCTSConfig mc; mc.iterations = 2000; RaveConfig rc; rc.equivalence_parameter = 0.0; return MCTS_RAVE(mc, rc).select_move(mid_game); });
    run_stress("mcts_rave", "k=1e7 (stuck on AMAF)", "equivalence_parameter", "1e7", mid_game, [&]
               { MCTSConfig mc; mc.iterations = 2000; RaveConfig rc; rc.equivalence_parameter = 1e7; return MCTS_RAVE(mc, rc).select_move(mid_game); });
    run_stress("mcts_rave", "init_amaf=10000 (drowned)", "initial_amaf_visits", "10000", mid_game, [&]
               { MCTSConfig mc; mc.iterations = 2000; RaveConfig rc; rc.initial_amaf_visits = 10000; return MCTS_RAVE(mc, rc).select_move(mid_game); });
    run_stress("mcts_rave", "I=100000 (massive)", "iterations", "100000", mid_game, [&]
               { MCTSConfig mc; mc.iterations = 100000; RaveConfig rc; return MCTS_RAVE(mc, rc).select_move(mid_game); });
    std::cout << '\n';

    // Impact of insane hyperparams on playing strength (10 games each: 5 Black + 5 White)
    std::cout << "[EXP 3B] Stress Test: Playing-Strength Degradation Under Insane Hyperparams (10 games/pair)\n";
    std::cout << std::left << std::setw(42) << "Stressed Agent vs Baseline"
              << std::setw(10) << "Stress W"
              << std::setw(10) << "Base W"
              << std::setw(8) << "Draws"
              << "Stress Win%\n";
    std::cout << std::string(82, '-') << '\n';

    std::vector<PairSpec> stress_pairs = {
        {"UCT(C=0.0 greedy) vs UCT(C=1.414)", make_uct(500, 0.0), make_uct(500, 1.414), 5},
        {"UCT(C=100 random) vs UCT(C=1.414)", make_uct(500, 100.0), make_uct(500, 1.414), 5},
        {"UCT(L=1 trunc) vs UCT(L=100)", make_uct(500, 1.414, 1), make_uct(500, 1.414, 100), 5},
        {"RAVE(k=1e7,init=10k) vs RAVE(default)", make_rave(500, 1e7, 10000), make_rave(500, 300.0, 0), 5},
        {"AB(stones,d=3) vs AB(territory,d=3)", make_ab(3, "stones"), make_ab(3, "territory"), 5}};

    for (const auto &p : stress_pairs)
    {
        MatchSummary ms = play_match(base_game, p.a, p.b, p.games_per_color);
        int total = ms.wins_a + ms.wins_b + ms.draws;
        double win_pct = 100.0 * (ms.wins_a + 0.5 * ms.draws) / std::max(1, total);
        std::cout << std::left << std::setw(42) << p.label
                  << std::setw(10) << ms.wins_a
                  << std::setw(10) << ms.wins_b
                  << std::setw(8) << ms.draws
                  << std::fixed << std::setprecision(1) << win_pct << "%\n" << std::flush;
        write_csv_row(csv, "stress_matchup", p.label, "games", std::to_string(total),
                      "FullGame", 1, -1, win_pct, ms.wins_a, ms.avg_time_a_ms);
    }
    std::cout << '\n';

    // =========================================================================
    // EXPERIMENT 4A: Poor Initialization — Alpha-Beta Move Ordering Collapse
    // =========================================================================
    std::cout << "[EXP 4A] Poor Initialization: Alpha-Beta Move Ordering (Heuristic vs None vs Reverse, Early)\n";
    std::cout << std::left << std::setw(7) << "Depth"
              << std::setw(12) << "Ordering"
              << std::setw(12) << "Nodes"
              << std::setw(12) << "Time(ms)"
              << std::setw(12) << "Slowdown"
              << std::setw(10) << "Move"
              << "ValEst\n";
    std::cout << std::string(76, '-') << '\n';

    const Game &early_game = states[1].game;
    for (int d : {1, 2, 3, 4})
    {
        double heur_nodes = 1.0;
        for (const std::string ord : {"heuristic", "none", "reverse"})
        {
            AlphaBetaConfig c;
            c.max_depth = d;
            c.evaluation_mode = "territory";
            c.move_ordering = ord;
            MoveResult r = AlphaBeta(c).select_move(early_game);
            if (ord == "heuristic")
                heur_nodes = std::max(1, r.iterations);
            double ratio = static_cast<double>(r.iterations) / heur_nodes;
            std::cout << std::left << std::setw(7) << d
                      << std::setw(12) << ord
                      << std::setw(12) << r.iterations
                      << std::setw(12) << std::fixed << std::setprecision(3) << r.time_ms
                      << std::setw(12) << std::setprecision(2) << ratio
                      << std::setw(10) << move_str(r.move, 5)
                      << std::setprecision(2) << r.value_estimate << '\n';
            write_csv_row(csv, "poor_init_ordering", "alpha_beta", "move_ordering_d" + std::to_string(d),
                          ord, "Early", 1, r.move, r.value_estimate, r.iterations, r.time_ms);
        }
    }
    std::cout << '\n';

    // =========================================================================
    // EXPERIMENT 4B: Poor Initialization — MCTS Seed Variance (10 Diverse Seeds)
    // =========================================================================
    std::cout << "[EXP 4B] Poor Initialization: MCTS Seed Sensitivity (10 Seeds on Midgame)\n";
    std::cout << std::left << std::setw(12) << "Algorithm"
              << std::setw(8) << "Iters"
              << std::setw(10) << "ValMean"
              << std::setw(10) << "ValStd"
              << std::setw(14) << "Val[Min,Max]"
              << "ModalMove (Agree%)\n";
    std::cout << std::string(78, '-') << '\n';

    const std::vector<uint64_t> seeds = {
        0ULL, 1ULL, 7ULL, 42ULL, 123ULL, 999ULL, 1337ULL, 65535ULL, 1000000ULL,
        std::numeric_limits<uint64_t>::max()};

    for (int it : {500, 5000})
    {
        for (const std::string alg : {"mcts_uct", "mcts_rave"})
        {
            std::vector<double> vals;
            std::map<int, int> move_counts;
            for (size_t si = 0; si < seeds.size(); ++si)
            {
                MCTSConfig mc;
                mc.iterations = it;
                mc.rollout_limit = 100;
                mc.exploration_constant = 1.414;
                mc.random_seed = seeds[si];
                RaveConfig rc;
                MoveResult r = (alg == "mcts_uct") ? MCTS_UCT(mc).select_move(mid_game)
                                                   : MCTS_RAVE(mc, rc).select_move(mid_game);
                vals.push_back(r.value_estimate);
                move_counts[r.move]++;
                write_csv_row(csv, "poor_init_seeds", alg, "iters_" + std::to_string(it),
                              std::to_string(seeds[si]), "Midgame", static_cast<int>(si + 1),
                              r.move, r.value_estimate, r.iterations, r.time_ms);
            }
            Stats vs = compute_stats(vals);
            int modal_move = -1;
            int modal_cnt = 0;
            for (const auto &kv : move_counts)
            {
                if (kv.second > modal_cnt)
                {
                    modal_cnt = kv.second;
                    modal_move = kv.first;
                }
            }
            double agree = 100.0 * modal_cnt / static_cast<double>(seeds.size());
            std::ostringstream range_ss;
            range_ss << "[" << std::fixed << std::setprecision(2) << vs.min_v
                     << "," << vs.max_v << "]";
            std::cout << std::left << std::setw(12) << alg
                      << std::setw(8) << it
                      << std::setw(10) << std::fixed << std::setprecision(3) << vs.mean
                      << std::setw(10) << std::setprecision(3) << vs.stdev
                      << std::setw(14) << range_ss.str()
                      << move_str(modal_move, 5) << " (" << std::setprecision(0) << agree << "%)\n";
        }
    }
    std::cout << '\n';

    // =========================================================================
    // EXPERIMENT 4C: Poor Initialization — Adversarial / Degenerate Boards
    // =========================================================================
    std::cout << "[EXP 4C] Poor Initialization: Adversarial / Degenerate Board States\n";
    std::cout << std::left << std::setw(18) << "Board State"
              << std::setw(12) << "Algorithm"
              << std::setw(10) << "Move"
              << std::setw(12) << "ValEst"
              << std::setw(12) << "Nodes/Iter"
              << "Time(ms)\n";
    std::cout << std::string(76, '-') << '\n';

    GameConfig suicide_cfg = base_game;
    suicide_cfg.allow_suicide = true;

    std::vector<NamedState> adv_states = {
        {"Terminal(2Pass)", build_state(base_game, {25, 25})},
        {"Crowded(20mv)", build_state(base_game, {0, 1, 5, 6, 10, 11, 15, 16, 20, 21, 2, 3, 7, 8, 12, 13, 17, 18, 22, 23})},
        {"Lopsided(6W)", build_lopsided_white_handicap(base_game, {12, 6, 8, 16, 18, 7})},
        {"SuicideAllowed", build_state(suicide_cfg, {1, 2, 5, 7, 6, 12})}};

    for (const auto &st : adv_states)
    {
        for (const std::string alg : {"alpha_beta", "mcts_uct", "mcts_rave"})
        {
            MoveResult r;
            if (alg == "alpha_beta")
            {
                AlphaBetaConfig c;
                c.max_depth = 4;
                r = AlphaBeta(c).select_move(st.game);
            }
            else if (alg == "mcts_uct")
            {
                MCTSConfig c;
                c.iterations = 2000;
                r = MCTS_UCT(c).select_move(st.game);
            }
            else
            {
                MCTSConfig mc;
                mc.iterations = 2000;
                RaveConfig rc;
                r = MCTS_RAVE(mc, rc).select_move(st.game);
            }
            std::cout << std::left << std::setw(18) << st.name
                      << std::setw(12) << alg
                      << std::setw(10) << move_str(r.move, st.game.board().size())
                      << std::setw(12) << std::fixed << std::setprecision(3) << r.value_estimate
                      << std::setw(12) << r.iterations
                      << std::setprecision(3) << r.time_ms << '\n';
            write_csv_row(csv, "poor_init_boards", alg, "board", st.name, st.name, 1,
                          r.move, r.value_estimate, r.iterations, r.time_ms);
        }
    }

    csv.close();
    std::cout << "\nSaved full raw results to: results/benchmark_results.csv\n";
    return 0;
}
