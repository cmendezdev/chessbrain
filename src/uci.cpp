#include "uci.h"
#include "movegen.h"
#include <iostream>
#include <sstream>
#include <chrono>
#include <algorithm>

namespace chessbrain {

UCIHandler::UCIHandler()
    : board_()
    , engine_()
    , nnue_()
    , stop_flag_(false)
    , searching_(false)
{
    // Attempt to load a default NNUE network
    // In a real deployment, the user would specify the path via setoption
    // Try a few common locations
    const char* default_paths[] = {
        "nn-82215d0fd0df.nnue",
        "default.nnue",
        nullptr
    };
    for (int i = 0; default_paths[i] != nullptr; ++i) {
        if (nnue_.load(default_paths[i])) {
            engine_.set_nnue(&nnue_);
            break;
        }
    }
}

UCIHandler::~UCIHandler() {
    cmd_stop();
    if (search_thread_.joinable()) {
        search_thread_.join();
    }
}

void UCIHandler::run() {
    std::string line;
    while (std::getline(std::cin, line)) {
        // Trim trailing carriage return
        if (!line.empty() && line.back() == '\r') line.pop_back();

        if (line.empty()) continue;

        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;

        if (cmd == "uci") {
            cmd_uci();
        } else if (cmd == "isready") {
            cmd_isready();
        } else if (cmd == "ucinewgame") {
            cmd_ucinewgame();
        } else if (cmd == "position") {
            std::string rest;
            std::getline(iss, rest);
            cmd_position(rest);
        } else if (cmd == "go") {
            std::string rest;
            std::getline(iss, rest);
            cmd_go(rest);
        } else if (cmd == "stop") {
            cmd_stop();
        } else if (cmd == "quit") {
            cmd_stop();
            break;
        } else if (cmd == "setoption") {
            std::string rest;
            std::getline(iss, rest);
            cmd_setoption(rest);
        }
        // Unknown commands are silently ignored per UCI spec
    }
}

void UCIHandler::cmd_uci() {
    std::cout << "id name chessbrain 0.1" << std::endl;
    std::cout << "id author Carlos Mendez" << std::endl;

    // Options
    std::cout << "option name Hash type spin default 64 min 1 max 65536" << std::endl;
    std::cout << "option name NNUE Path type string default default.nnue" << std::endl;

    std::cout << "uciok" << std::endl;
}

void UCIHandler::cmd_isready() {
    // Wait for any ongoing search to finish
    wait_for_search();
    std::cout << "readyok" << std::endl;
}

void UCIHandler::cmd_ucinewgame() {
    wait_for_search();
    board_ = Board();
    engine_.clear_tt();
}

void UCIHandler::cmd_position(const std::string& args) {
    wait_for_search();

    std::istringstream iss(args);
    std::string token;
    iss >> token; // "startpos" or "fen"

    if (token == "startpos") {
        board_ = Board();
    } else if (token == "fen") {
        // Read FEN string: 6 space-separated fields
        std::string fen;
        for (int i = 0; i < 6; ++i) {
            std::string part;
            if (iss >> part) {
                if (i > 0) fen += " ";
                fen += part;
            }
        }
        if (!fen.empty()) {
            board_ = Board(fen);
        }
    }

    // Check for "moves" keyword
    std::string moves_token;
    while (iss >> token) {
        if (token == "moves") {
            // Read all subsequent tokens as moves
            std::string move_str;
            while (iss >> move_str) {
                Move m = str_to_move(move_str);
                if (m == NO_MOVE) {
                    // Try to parse more carefully: might need to figure out
                    // if it's a promotion or disambiguation
                    continue;
                }
                // Find the move in the legal move list
                std::vector<Move> legal;
                MoveGenerator::generate_legal(board_, legal);
                bool found = false;
                for (Move lm : legal) {
                    if (move_to_str(lm) == move_str || move_to_str(lm, true) == move_str) {
                        board_.make_move(lm);
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    // Try direct parse
                    Move parsed = str_to_move(move_str);
                    if (parsed != NO_MOVE) {
                        board_.make_move(parsed);
                    }
                }
            }
            break;
        }
    }
}

void UCIHandler::cmd_go(const std::string& args) {
    wait_for_search();

    // Parse go parameters
    std::istringstream iss(args);
    std::string token;

    int wtime = 0, btime = 0, winc = 0, binc = 0;
    int movestogo = 0;
    int depth = MAX_DEPTH;
    int movetime = 0;
    bool infinite = false;

    while (iss >> token) {
        if (token == "wtime" && (iss >> wtime)) continue;
        if (token == "btime" && (iss >> btime)) continue;
        if (token == "winc"  && (iss >> winc))  continue;
        if (token == "binc"  && (iss >> binc))  continue;
        if (token == "movestogo" && (iss >> movestogo)) continue;
        if (token == "depth" && (iss >> depth)) continue;
        if (token == "movetime" && (iss >> movetime)) continue;
        if (token == "infinite") { infinite = true; continue; }
        // ignore unknown tokens
    }

    // Calculate time limits
    int64_t time_limit = 0;
    int64_t soft_limit = 0;

    if (movetime > 0) {
        time_limit = movetime;
        soft_limit = movetime / 2;
    } else if (!infinite) {
        Color us = board_.side_to_move();
        int our_time = (us == WHITE) ? wtime : btime;
        int our_inc  = (us == WHITE) ? winc  : binc;

        if (movestogo > 0) {
            time_limit = (our_time / movestogo) + our_inc;
            soft_limit = time_limit / 2;
        } else {
            // Typical formula: use ~2.5% of remaining time + increment
            time_limit = (our_time / 40) + our_inc;
            soft_limit = time_limit / 2;
        }

        // Safety clamp
        if (our_time > 0 && time_limit > our_time / 2) {
            time_limit = our_time / 2;
        }
    }

    // Set up search context
    search_ctx_ = SearchContext();
    search_ctx_.stop_flag = &stop_flag_;
    search_ctx_.time_limit_ms = time_limit;
    search_ctx_.soft_time_limit_ms = soft_limit;
    search_ctx_.infinite = infinite;
    search_ctx_.max_depth = depth;
    stop_flag_ = false;

    // Launch search in background thread
    searching_ = true;
    search_thread_ = std::thread([this]() {
        start_search();
    });
}

void UCIHandler::cmd_stop() {
    if (searching_) {
        stop_flag_ = true;
        wait_for_search();
    }
}

void UCIHandler::cmd_setoption(const std::string& args) {
    // Parse "name <name> value <value>"
    std::istringstream iss(args);
    std::string token;
    std::string name, value;

    while (iss >> token) {
        if (token == "name") {
            // Read name (may contain spaces)
            std::string n;
            while (iss >> n && n != "value") {
                if (!name.empty()) name += " ";
                name += n;
            }
            if (n == "value") {
                std::getline(iss, value);
                // Trim leading space
                if (!value.empty() && value[0] == ' ') value = value.substr(1);
            }
            break;
        }
    }

    if (name == "Hash") {
        try {
            int mb = std::stoi(value);
            engine_.set_tt_size(mb);
        } catch (...) {}
    } else if (name == "NNUE Path") {
        if (nnue_.load(value)) {
            engine_.set_nnue(&nnue_);
        }
    }
}

void UCIHandler::start_search() {
    search_ctx_.start_time = std::chrono::steady_clock::now();

    Move best = engine_.search(board_, search_ctx_);

    std::cout << "bestmove " << move_to_str(best) << std::endl;
    searching_ = false;
}

void UCIHandler::wait_for_search() {
    if (searching_ && search_thread_.joinable()) {
        search_thread_.join();
        searching_ = false;
    }
}

} // namespace chessbrain

