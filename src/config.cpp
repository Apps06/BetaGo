#include "config.h"
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace
{
    std::string extract_raw_value(const std::string &text, const std::string &key)
    {
        size_t pos = text.find("\"" + key + "\"");
        if (pos == std::string::npos)
            return "";
        pos = text.find(':', pos);
        if (pos == std::string::npos)
            return "";
        size_t start = text.find_first_not_of(" \t\n\r\"", pos + 1);
        size_t end = text.find_first_of(",}\"\n\r", start);
        return text.substr(start, end - start);
    }
} // namespace

Config Config::load_from_file(const std::string &path)
{
    std::ifstream file(path);
    if (!file.is_open())
        throw std::runtime_error("Cannot open config: " + path);
    std::stringstream ss;
    ss << file.rdbuf();
    std::string text = ss.str();

    Config cfg;
    if (auto v = extract_raw_value(text, "board_size"); !v.empty())
        cfg.game.board_size = std::stoi(v);
    if (auto v = extract_raw_value(text, "komi"); !v.empty())
        cfg.game.komi = std::stod(v);
    if (auto v = extract_raw_value(text, "max_moves"); !v.empty())
        cfg.game.max_moves = std::stoi(v);
    if (auto v = extract_raw_value(text, "allow_suicide"); !v.empty())
        cfg.game.allow_suicide = (v == "true");

    if (auto v = extract_raw_value(text, "active"); !v.empty())
        cfg.active_algorithm = v;

    if (auto v = extract_raw_value(text, "iterations"); !v.empty())
        cfg.mcts.iterations = std::stoi(v);
    if (auto v = extract_raw_value(text, "rollout_limit"); !v.empty())
        cfg.mcts.rollout_limit = std::stoi(v);
    if (auto v = extract_raw_value(text, "exploration_constant"); !v.empty())
        cfg.mcts.exploration_constant = std::stod(v);
    if (auto v = extract_raw_value(text, "random_seed"); !v.empty())
        cfg.mcts.random_seed = std::stoull(v);

    if (auto v = extract_raw_value(text, "enabled"); !v.empty())
        cfg.rave.enabled = (v == "true");
    if (auto v = extract_raw_value(text, "equivalence_parameter"); !v.empty())
        cfg.rave.equivalence_parameter = std::stod(v);
    if (auto v = extract_raw_value(text, "initial_amaf_visits"); !v.empty())
        cfg.rave.initial_amaf_visits = std::stoi(v);

    if (auto v = extract_raw_value(text, "max_depth"); !v.empty())
        cfg.alpha_beta.max_depth = std::stoi(v);
    if (auto v = extract_raw_value(text, "evaluation_mode"); !v.empty())
        cfg.alpha_beta.evaluation_mode = v;

    return cfg;
}