#include "server.h"
#include "alpha_beta.h"
#include "config.h"
#include "game.h"
#include "mcts.h"
#include "mcts_rave.h"
#include "mcts_uct.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_t = SOCKET;
static constexpr socket_t kInvalidSocket = INVALID_SOCKET;
static void close_socket(socket_t s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
static constexpr socket_t kInvalidSocket = -1;
static void close_socket(socket_t s) { close(s); }
#endif

namespace fs = std::filesystem;

namespace
{
std::string find_web_dir()
{
    for (const auto &candidate : {"web", "../web", "../../web"})
    {
        if (fs::exists(candidate) && fs::is_directory(candidate))
            return fs::canonical(candidate).string();
    }
    return "web";
}

// Lightweight JSON value extractors for flat request objects
size_t find_json_value_start(const std::string &json, const std::string &key)
{
    std::string pattern = "\"" + key + "\"";
    size_t pos = json.find(pattern);
    if (pos == std::string::npos)
        return std::string::npos;
    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos)
        return std::string::npos;
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos])))
        ++pos;
    return pos;
}

std::string json_get_string(const std::string &json, const std::string &key, const std::string &fallback)
{
    size_t pos = find_json_value_start(json, key);
    if (pos == std::string::npos || pos >= json.size() || json[pos] != '"')
        return fallback;
    size_t end = json.find('"', pos + 1);
    if (end == std::string::npos)
        return fallback;
    return json.substr(pos + 1, end - pos - 1);
}

double json_get_number(const std::string &json, const std::string &key, double fallback)
{
    size_t pos = find_json_value_start(json, key);
    if (pos == std::string::npos || pos >= json.size())
        return fallback;
    try
    {
        return std::stod(json.substr(pos));
    }
    catch (...)
    {
        return fallback;
    }
}

int json_get_int(const std::string &json, const std::string &key, int fallback)
{
    return static_cast<int>(json_get_number(json, key, static_cast<double>(fallback)));
}

bool json_get_bool(const std::string &json, const std::string &key, bool fallback)
{
    size_t pos = find_json_value_start(json, key);
    if (pos == std::string::npos)
        return fallback;
    if (json.compare(pos, 4, "true") == 0)
        return true;
    if (json.compare(pos, 5, "false") == 0)
        return false;
    return json_get_int(json, key, fallback ? 1 : 0) != 0;
}

std::vector<int> json_get_int_array(const std::string &json, const std::string &key)
{
    std::vector<int> out;
    size_t pos = find_json_value_start(json, key);
    if (pos == std::string::npos || pos >= json.size() || json[pos] != '[')
        return out;
    size_t end = json.find(']', pos + 1);
    if (end == std::string::npos)
        return out;
    std::string inner = json.substr(pos + 1, end - pos - 1);
    std::replace(inner.begin(), inner.end(), ',', ' ');
    std::istringstream iss(inner);
    int val = 0;
    while (iss >> val)
        out.push_back(val);
    return out;
}

MoveResult run_algo(const std::string &algo, const Config &cfg, const Game &game)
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

Config parse_config_from_json(const std::string &body)
{
    Config cfg;
    cfg.game.board_size = std::clamp(json_get_int(body, "board_size", 5), 3, 13);
    cfg.game.komi = json_get_number(body, "komi", 2.5);
    cfg.game.max_moves = std::max(10, json_get_int(body, "max_moves", 100));
    cfg.game.allow_suicide = json_get_bool(body, "allow_suicide", false);

    cfg.mcts.iterations = std::max(1, json_get_int(body, "iterations", 1000));
    cfg.mcts.rollout_limit = std::max(10, json_get_int(body, "rollout_limit", 100));
    cfg.mcts.exploration_constant = json_get_number(body, "exploration_constant", 1.414);
    cfg.mcts.random_seed = static_cast<uint64_t>(std::max(1, json_get_int(body, "random_seed", 42)));

    cfg.rave.enabled = true;
    cfg.rave.equivalence_parameter = std::max(1.0, json_get_number(body, "equivalence_parameter", 300.0));

    cfg.alpha_beta.max_depth = std::clamp(json_get_int(body, "max_depth", 4), 1, 8);
    cfg.alpha_beta.evaluation_mode = json_get_string(body, "evaluation_mode", "territory");
    return cfg;
}

std::string handle_api_web(const std::string &body)
{
    try
    {
        Config cfg = parse_config_from_json(body);
        std::string algo = json_get_string(body, "algo", "info");
        std::vector<int> history = json_get_int_array(body, "history");

        Game game(cfg.game);
        for (int m : history)
        {
            if (!game.step(m))
                return "{\"ok\":false,\"error\":\"Invalid move in history\"}";
        }

        MoveResult res;
        if (algo == "info")
        {
            res.move = -1;
        }
        else if (algo == "human")
        {
            int candidate = json_get_int(body, "candidate_move", -1);
            if (game.is_terminal() || !game.step(candidate))
                return "{\"ok\":false,\"error\":\"Illegal move\"}";
            res.move = candidate;
        }
        else
        {
            if (!game.is_terminal())
            {
                res = run_algo(algo, cfg, game);
                game.step(res.move);
            }
            else
            {
                res.move = game.board().pass_move();
            }
        }

        std::ostringstream oss;
        oss << "{\"ok\":true"
            << ",\"move\":" << res.move
            << ",\"value_estimate\":" << res.value_estimate
            << ",\"time_ms\":" << res.time_ms
            << ",\"iterations\":" << res.iterations
            << ",\"board_size\":" << game.board().size()
            << ",\"current_player\":" << game.current_player()
            << ",\"is_terminal\":" << (game.is_terminal() ? "true" : "false")
            << ",\"winner\":" << (game.is_terminal() ? game.winner() : 0)
            << ",\"pass_move\":" << game.board().pass_move()
            << ",\"board\":[";
        for (int i = 0; i < game.board().num_cells(); ++i)
        {
            if (i > 0)
                oss << ',';
            oss << static_cast<int>(game.board().at(i));
        }
        oss << "],\"legal_moves\":[";
        if (!game.is_terminal())
        {
            std::vector<int> legal = game.legal_moves();
            for (size_t i = 0; i < legal.size(); ++i)
            {
                if (i > 0)
                    oss << ',';
                oss << legal[i];
            }
        }
        oss << "]}";
        return oss.str();
    }
    catch (const std::exception &e)
    {
        return std::string("{\"ok\":false,\"error\":\"") + e.what() + "\"}";
    }
}

std::string handle_api_sim(const std::string &body)
{
    try
    {
        Config cfg = parse_config_from_json(body);
        std::string algo_a = json_get_string(body, "algo_a", "mcts_uct");
        std::string algo_b = json_get_string(body, "algo_b", "mcts");
        int num_games = std::clamp(json_get_int(body, "num_games", 10), 1, 200);
        bool swap_colors = json_get_bool(body, "swap_colors", true);

        auto t0 = std::chrono::steady_clock::now();
        int a_wins = 0, b_wins = 0, draws = 0, total_moves = 0;

        for (int g = 0; g < num_games; ++g)
        {
            bool swapped = swap_colors && (g % 2 == 1);
            const std::string &black_algo = swapped ? algo_b : algo_a;
            const std::string &white_algo = swapped ? algo_a : algo_b;

            Config gcfg = cfg;
            gcfg.mcts.random_seed = cfg.mcts.random_seed + static_cast<uint64_t>(g) * 1315423911ULL;

            Game game(gcfg.game);
            while (!game.is_terminal())
            {
                const std::string &active = (game.current_player() == 1) ? black_algo : white_algo;
                MoveResult res = run_algo(active, gcfg, game);
                if (!game.step(res.move))
                    game.step(game.board().pass_move());
                total_moves++;
            }

            int w = game.winner();
            if (w == 0)
                draws++;
            else if ((w == 1 && !swapped) || (w == -1 && swapped))
                a_wins++;
            else
                b_wins++;
        }

        double elapsed_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        double avg_moves = static_cast<double>(total_moves) / num_games;

        std::ostringstream oss;
        oss << "{\"ok\":true"
            << ",\"games\":" << num_games
            << ",\"algo_a\":\"" << algo_a << "\""
            << ",\"algo_b\":\"" << algo_b << "\""
            << ",\"algo_a_wins\":" << a_wins
            << ",\"algo_b_wins\":" << b_wins
            << ",\"draws\":" << draws
            << ",\"avg_moves\":" << avg_moves
            << ",\"total_time_ms\":" << elapsed_ms
            << "}";
        return oss.str();
    }
    catch (const std::exception &e)
    {
        return std::string("{\"ok\":false,\"error\":\"") + e.what() + "\"}";
    }
}

std::string content_type_for(const fs::path &p)
{
    std::string ext = p.extension().string();
    if (ext == ".html")
        return "text/html; charset=utf-8";
    if (ext == ".css")
        return "text/css; charset=utf-8";
    if (ext == ".js")
        return "application/javascript; charset=utf-8";
    if (ext == ".json")
        return "application/json; charset=utf-8";
    if (ext == ".svg")
        return "image/svg+xml";
    return "application/octet-stream";
}

void send_response(socket_t client, const std::string &status, const std::string &ctype, const std::string &body)
{
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << "\r\n"
        << "Content-Type: " << ctype << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Connection: close\r\n"
        << "Cache-Control: no-store\r\n\r\n"
        << body;
    std::string raw = oss.str();
    size_t sent = 0;
    while (sent < raw.size())
    {
        int n = send(client, raw.data() + sent, static_cast<int>(raw.size() - sent), 0);
        if (n <= 0)
            break;
        sent += static_cast<size_t>(n);
    }
}

void handle_client(socket_t client, const std::string &web_dir)
{
    std::string req;
    char buf[4096];
    size_t header_end = std::string::npos;
    size_t content_length = 0;

    while (true)
    {
        int n = recv(client, buf, sizeof(buf), 0);
        if (n <= 0)
            break;
        req.append(buf, static_cast<size_t>(n));
        if (header_end == std::string::npos)
        {
            header_end = req.find("\r\n\r\n");
            if (header_end != std::string::npos)
            {
                std::string headers = req.substr(0, header_end);
                std::string lower = headers;
                std::transform(lower.begin(), lower.end(), lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                size_t cl = lower.find("content-length:");
                if (cl != std::string::npos)
                {
                    content_length = static_cast<size_t>(std::stoul(lower.substr(cl + 15)));
                }
            }
        }
        if (header_end != std::string::npos && req.size() >= header_end + 4 + content_length)
            break;
    }

    if (header_end == std::string::npos)
    {
        close_socket(client);
        return;
    }

    size_t line_end = req.find("\r\n");
    std::istringstream line_ss(req.substr(0, line_end));
    std::string method, path;
    line_ss >> method >> path;

    size_t qpos = path.find('?');
    if (qpos != std::string::npos)
        path = path.substr(0, qpos);

    std::string body = req.substr(header_end + 4, content_length);

    if (method == "POST" && path == "/api/web")
    {
        send_response(client, "200 OK", "application/json; charset=utf-8", handle_api_web(body));
    }
    else if (method == "POST" && path == "/api/sim")
    {
        send_response(client, "200 OK", "application/json; charset=utf-8", handle_api_sim(body));
    }
    else if (method == "GET")
    {
        if (path == "/")
            path = "/index.html";
        if (path.find("..") != std::string::npos)
        {
            send_response(client, "403 Forbidden", "text/plain", "Forbidden");
            close_socket(client);
            return;
        }
        fs::path file_path = fs::path(web_dir) / path.substr(1);
        if (!fs::exists(file_path) || !fs::is_regular_file(file_path))
        {
            send_response(client, "404 Not Found", "text/plain", "Not Found");
        }
        else
        {
            std::ifstream ifs(file_path, std::ios::binary);
            std::ostringstream file_ss;
            file_ss << ifs.rdbuf();
            send_response(client, "200 OK", content_type_for(file_path), file_ss.str());
        }
    }
    else
    {
        send_response(client, "405 Method Not Allowed", "text/plain", "Method Not Allowed");
    }

    close_socket(client);
}
} // namespace

int run_http_server(int port)
{
#ifdef _WIN32
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        std::cerr << "WSAStartup failed\n";
        return 1;
    }
#endif

    socket_t srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv == kInvalidSocket)
    {
        std::cerr << "Failed to create socket\n";
        return 1;
    }

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(static_cast<uint16_t>(port));

    if (bind(srv, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0)
    {
        std::cerr << "Bind failed on port " << port << "\n";
        close_socket(srv);
        return 1;
    }

    if (listen(srv, 16) != 0)
    {
        std::cerr << "Listen failed\n";
        close_socket(srv);
        return 1;
    }

    std::string web_dir = find_web_dir();
    std::cout << "BetaGo C++ Web Server running at http://127.0.0.1:" << port << "\n"
              << "Serving static files from: " << web_dir << std::endl;

    while (true)
    {
        socket_t client = accept(srv, nullptr, nullptr);
        if (client == kInvalidSocket)
            continue;
        std::thread(handle_client, client, web_dir).detach();
    }

    close_socket(srv);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
