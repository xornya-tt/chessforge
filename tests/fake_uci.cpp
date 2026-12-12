// A tiny UCI engine used only by the tests: it speaks just enough UCI to exercise ComputerPlayer
// (process reuse, options, Chess960 move notation, score parsing) without needing a real Stockfish.
#include "chess.hpp"
#include "engine.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace chessforge;

int main() {
    if (const char* log = std::getenv("FAKE_UCI_LOG")) std::ofstream(log, std::ios::app) << "start\n";
    bool chess960 = false;
    bool limited = false;
    std::string elo;
    std::string fen;
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream words(line);
        std::string command;
        words >> command;
        if (command == "uci") {
            std::cout << "id name FakeFish\nuciok\n" << std::flush;
        } else if (command == "isready") {
            std::cout << "readyok\n" << std::flush;
        } else if (command == "setoption") {
            std::string token, name, value;
            words >> token;  // name
            while (words >> token && token != "value") name += (name.empty() ? "" : " ") + token;
            words >> value;
            if (name == "UCI_Chess960") chess960 = value == "true";
            if (name == "UCI_LimitStrength") limited = value == "true";
            if (name == "UCI_Elo") elo = value;
        } else if (command == "position") {
            std::string token;
            words >> token;  // fen
            std::getline(words, fen);
            if (!fen.empty() && fen.front() == ' ') fen.erase(0, 1);
        } else if (command == "go") {
            Board board;
            board.setChess960(chess960);
            if (!board.loadFen(fen)) { std::cout << "bestmove (none)\n" << std::flush; continue; }
            const SearchResult result = builtinSearch(board, 3, 300);
            if (!result.best) { std::cout << "bestmove (none)\n" << std::flush; continue; }
            std::cout << "info string limited " << (limited ? elo : "no") << '\n';
            std::cout << "info depth 2 score cp 5 lowerbound pv " << board.uci(*result.best) << '\n';
            std::cout << "info depth " << result.depth << " score ";
            if (result.score.isMate) std::cout << "mate " << result.score.mateIn; else std::cout << "cp " << result.score.cp;
            std::cout << " pv " << board.uci(*result.best) << '\n';
            std::cout << "bestmove " << board.uci(*result.best) << '\n' << std::flush;
        } else if (command == "quit") {
            return 0;
        }
    }
    return 0;
}
