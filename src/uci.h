#pragma once

#include "types.h"
#include "board.h"
#include "search.h"
#include "nnue.h"
#include <string>
#include <atomic>
#include <thread>

namespace chessbrain {

/**
 * UCI (Universal Chess Interface) protocol handler.
 *
 * Parses incoming commands from the GUI and dispatches to the
 * search engine. Runs in its own thread so the search can be
 * stopped asynchronously via the "stop" command.
 */
class UCIHandler {
public:
    UCIHandler();
    ~UCIHandler();

    /**
     * Main loop: reads commands from stdin and processes them.
     * Blocks until "quit" is received.
     */
    void run();

private:
    // --- Command handlers ---
    void cmd_uci();
    void cmd_isready();
    void cmd_ucinewgame();
    void cmd_position(const std::string& args);
    void cmd_go(const std::string& args);
    void cmd_stop();
    void cmd_setoption(const std::string& args);

    // --- Internal ---
    void start_search();
    void wait_for_search();

    Board board_;
    SearchEngine engine_;
    NNUE nnue_;
    SearchContext search_ctx_;
    std::atomic<bool> stop_flag_;
    std::thread search_thread_;
    bool searching_;
};

} // namespace chessbrain
