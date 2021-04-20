#include "uci.h"
#include <iostream>

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char* argv[]) {
    // On Windows, configure console for UTF-8 output and disable
    // buffering so UCI GUI can read responses immediately.
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    // Disable I/O buffering -- UCI protocol requires real-time communication
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    std::cout.setf(std::ios::unitbuf);

    chessbrain::UCIHandler handler;

    // If a FEN is passed as argument, just evaluate and exit
    // (useful for debugging the evaluation function)
    if (argc == 2 && std::string(argv[1]) == "--eval") {
        chessbrain::Board board;
        chessbrain::Evaluator eval;
        std::cout << "Starting position eval: " << eval.evaluate(board) << " cp" << std::endl;
        return 0;
    }

    handler.run();
    return 0;
}

