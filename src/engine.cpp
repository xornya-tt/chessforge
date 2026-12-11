#include "engine.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <limits>
#include <sstream>
#include <utility>
#include <vector>

#ifdef __linux__
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace chessforge {
namespace {

int evaluate(const Board& board, int mobilityMoves) {
    int score = 0;
    for (int square = 0; square < 64; ++square) {
        const Piece piece = board.at(square);
        if (piece.empty()) continue;
        const int value = materialValue(piece.type);
        score += piece.color == Color::White ? value : -value;
    }
    return score + mobilityMoves * (board.sideToMove() == Color::White ? 2 : -2);
}

// Alpha-beta search. Legal moves are generated once per node and applied without re-validation.
int minimax(const Board& board, int depth, int alpha, int beta) {
    if (board.halfmoveClock() >= 100 || board.insufficientMaterial()) return 0;
    const auto moves = board.legalMoves();
    const bool whiteToMove = board.sideToMove() == Color::White;
    if (moves.empty()) {
        if (!board.inCheck(board.sideToMove())) return 0;
        return whiteToMove ? -100000 - depth : 100000 + depth;
    }
    if (depth == 0) return evaluate(board, static_cast<int>(moves.size()));

    if (whiteToMove) {
        int best = std::numeric_limits<int>::min();
        for (const Move& move : moves) {
            Board next = board;
            next.playUnchecked(move);
            best = std::max(best, minimax(next, depth - 1, alpha, beta));
            alpha = std::max(alpha, best);
            if (beta <= alpha) break;
        }
        return best;
    }

    int best = std::numeric_limits<int>::max();
    for (const Move& move : moves) {
        Board next = board;
        next.playUnchecked(move);
        best = std::min(best, minimax(next, depth - 1, alpha, beta));
        beta = std::min(beta, best);
        if (beta <= alpha) break;
    }
    return best;
}

PieceType promotionFromUci(char value) {
    switch (value) {
        case 'q': return PieceType::Queen;
        case 'r': return PieceType::Rook;
        case 'b': return PieceType::Bishop;
        case 'n': return PieceType::Knight;
        default: return PieceType::Queen;
    }
}

#ifdef __linux__
bool writeAll(int fd, const std::string& value) {
    if (fd < 0) return false;
    const char* data = value.data();
    std::size_t left = value.size();
    while (left > 0) {
        const ssize_t written = write(fd, data, left);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return false;
        data += written;
        left -= static_cast<std::size_t>(written);
    }
    return true;
}

std::optional<std::string> readLine(int fd, int timeoutMs) {
    std::string line;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        pollfd descriptor{fd, POLLIN, 0};
        const int result = poll(&descriptor, 1, static_cast<int>(std::max<long long>(1, remaining)));
        if (result < 0 && errno == EINTR) continue;
        if (result <= 0) return std::nullopt;
        char value = '\0';
        const ssize_t received = read(fd, &value, 1);
        if (received != 1) return std::nullopt;
        if (value == '\n') return line;
        if (value != '\r') line += value;
    }
    return std::nullopt;
}
#endif

}  // namespace

ComputerPlayer::ComputerPlayer(std::filesystem::path stockfishPath) : stockfishPath_(std::move(stockfishPath)) {}

ComputerPlayer::~ComputerPlayer() { stopProcess(); }

bool ComputerPlayer::hasStockfish() const {
    std::error_code error;
    return std::filesystem::is_regular_file(stockfishPath_, error);
}

std::optional<Move> ComputerPlayer::chooseMove(const Board& board, int elo, int milliseconds) const {
    if (usesStockfish(elo)) {
        if (const auto engineMove = askStockfish(board, elo, milliseconds)) return engineMove;
    }
    return fallbackMove(board, elo);
}

#ifdef __linux__
bool ComputerPlayer::processAlive() const {
    if (pid_ <= 0) return false;
    int status = 0;
    const pid_t result = waitpid(static_cast<pid_t>(pid_), &status, WNOHANG);
    if (result == 0) return true;
    stopProcess();
    return false;
}

void ComputerPlayer::stopProcess() const {
    if (pid_ > 0) {
        writeAll(inFd_, "quit\n");
    }
    if (inFd_ >= 0) close(inFd_);
    if (outFd_ >= 0) close(outFd_);
    inFd_ = -1;
    outFd_ = -1;
    if (pid_ > 0) {
        int status = 0;
        if (waitpid(static_cast<pid_t>(pid_), &status, WNOHANG) == 0) {
            kill(static_cast<pid_t>(pid_), SIGTERM);
            waitpid(static_cast<pid_t>(pid_), &status, 0);
        }
    }
    pid_ = -1;
    configuredElo_ = -1;
}

std::optional<std::string> ComputerPlayer::readUntil(const std::string& prefix, int timeoutMs) const {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if (remaining <= 0) return std::nullopt;
        const auto line = readLine(outFd_, static_cast<int>(remaining));
        if (!line) return std::nullopt;
        if (line->rfind(prefix, 0) == 0) return line;
    }
}

bool ComputerPlayer::startProcess() const {
    stopProcess();
    std::signal(SIGPIPE, SIG_IGN);

    int inputPipe[2]{-1, -1};
    int outputPipe[2]{-1, -1};
    if (pipe2(inputPipe, O_CLOEXEC) != 0) return false;
    if (pipe2(outputPipe, O_CLOEXEC) != 0) {
        close(inputPipe[0]);
        close(inputPipe[1]);
        return false;
    }

    const std::string binary = stockfishPath_.string();
    const pid_t child = fork();
    if (child < 0) {
        close(inputPipe[0]);
        close(inputPipe[1]);
        close(outputPipe[0]);
        close(outputPipe[1]);
        return false;
    }
    if (child == 0) {
        dup2(inputPipe[0], STDIN_FILENO);
        dup2(outputPipe[1], STDOUT_FILENO);
        dup2(outputPipe[1], STDERR_FILENO);
        execl(binary.c_str(), "stockfish", static_cast<char*>(nullptr));
        _exit(127);
    }
    close(inputPipe[0]);
    close(outputPipe[1]);
    pid_ = static_cast<int>(child);
    inFd_ = inputPipe[1];
    outFd_ = outputPipe[0];

    if (!writeAll(inFd_, "uci\n") || !readUntil("uciok", 8000) ||
        !writeAll(inFd_, "isready\n") || !readUntil("readyok", 8000)) {
        stopProcess();
        return false;
    }
    return true;
}

// elo <= 0 selects full strength.
bool ComputerPlayer::configure(int elo) const {
    if (configuredElo_ == elo) return true;
    const bool limited = elo > 0;
    const bool ok = (limited ? writeAll(inFd_, "setoption name UCI_LimitStrength value true\n") &&
                                   writeAll(inFd_, "setoption name UCI_Elo value " + std::to_string(elo) + "\n")
                             : writeAll(inFd_, "setoption name UCI_LimitStrength value false\n")) &&
                    writeAll(inFd_, "isready\n") && readUntil("readyok", 4000);
    if (!ok) {
        stopProcess();
        return false;
    }
    configuredElo_ = elo;
    return true;
}

bool ComputerPlayer::stockfishAnalyse(const Board& board, int milliseconds, Evaluation& out) const {
    if (!processAlive() && !startProcess()) return false;
    if (!configure(0)) return false;
    const int thinkMs = std::clamp(milliseconds, 50, 5000);
    if (!writeAll(inFd_, std::string("setoption name UCI_Chess960 value ") + (board.isChess960() ? "true" : "false") + "\n") ||
        !writeAll(inFd_, "position fen " + board.uciPosition() + "\n") ||
        !writeAll(inFd_, "go movetime " + std::to_string(thinkMs) + "\n")) {
        stopProcess();
        return false;
    }
    const int sign = board.sideToMove() == Color::White ? 1 : -1;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(thinkMs + 3000);
    bool haveScore = false;
    while (true) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        const auto line = remaining > 0 ? readLine(outFd_, static_cast<int>(remaining)) : std::nullopt;
        if (!line) {
            stopProcess();
            return false;
        }
        if (line->rfind("bestmove ", 0) == 0) {
            std::istringstream parser(*line);
            std::string tag;
            parser >> tag >> out.best;
            if (out.best == "(none)") out.best.clear();
            break;
        }
        if (line->rfind("info ", 0) != 0 || line->find(" score ") == std::string::npos) continue;
        if (line->find("lowerbound") != std::string::npos || line->find("upperbound") != std::string::npos) continue;
        std::istringstream parser(*line);
        std::string token;
        while (parser >> token) {
            if (token != "score") continue;
            std::string kind;
            int value = 0;
            if (parser >> kind >> value) {
                if (kind == "cp") { out.cp = value * sign; out.mate = 0; haveScore = true; }
                else if (kind == "mate") { out.mate = value * sign; out.cp = (value > 0 ? 10000 : -10000) * sign; haveScore = true; }
            }
            break;
        }
    }
    out.valid = haveScore;
    return haveScore;
}

std::optional<Move> ComputerPlayer::askStockfish(const Board& board, int elo, int milliseconds) const {
    if (!processAlive() && !startProcess()) return std::nullopt;

    if (!configure(std::clamp(elo, MinStockfishElo, 3190))) return std::nullopt;

    const int thinkMs = std::clamp(milliseconds, 80, 5000);
    if (!writeAll(inFd_, std::string("setoption name UCI_Chess960 value ") + (board.isChess960() ? "true" : "false") + "\n") ||
        !writeAll(inFd_, "position fen " + board.uciPosition() + "\n") ||
        !writeAll(inFd_, "go movetime " + std::to_string(thinkMs) + "\n")) {
        stopProcess();
        return std::nullopt;
    }
    const auto reply = readUntil("bestmove ", std::clamp(thinkMs + 1200, 1500, 7000));
    if (!reply) {
        stopProcess();
        return std::nullopt;
    }

    std::istringstream parser(*reply);
    std::string tag;
    std::string uci;
    parser >> tag >> uci;
    if (uci.size() < 4 || uci == "(none)") return std::nullopt;
    const int from = Board::fromAlgebraic(uci.substr(0, 2));
    const int to = Board::fromAlgebraic(uci.substr(2, 2));
    const PieceType promotion = uci.size() >= 5 ? promotionFromUci(uci[4]) : PieceType::Queen;
    return board.findLegalMove(from, to, promotion);
}
#else
bool ComputerPlayer::processAlive() const { return false; }
void ComputerPlayer::stopProcess() const {}
bool ComputerPlayer::startProcess() const { return false; }
bool ComputerPlayer::configure(int) const { return false; }
bool ComputerPlayer::stockfishAnalyse(const Board&, int, Evaluation&) const { return false; }
std::optional<std::string> ComputerPlayer::readUntil(const std::string&, int) const { return std::nullopt; }
std::optional<Move> ComputerPlayer::askStockfish(const Board&, int, int) const { return std::nullopt; }
#endif

namespace {
struct Candidate { Move move; int score; };

std::vector<Candidate> rankMoves(const Board& board, int depth) {
    std::vector<Candidate> ranked;
    for (const Move& move : board.legalMoves()) {
        Board next = board;
        next.playUnchecked(move);
        ranked.push_back({move, minimax(next, depth - 1, std::numeric_limits<int>::min() + 1, std::numeric_limits<int>::max() - 1)});
    }
    const bool white = board.sideToMove() == Color::White;
    std::sort(ranked.begin(), ranked.end(), [white](const Candidate& left, const Candidate& right) {
        return white ? left.score > right.score : left.score < right.score;
    });
    return ranked;
}
}  // namespace

Evaluation ComputerPlayer::analyse(const Board& board, int milliseconds) const {
    Evaluation result;
    const GameState state = board.gameState();
    if (state != GameState::Playing) {
        result.valid = true;
        result.cp = state == GameState::WhiteWon ? 10000 : state == GameState::BlackWon ? -10000 : 0;
        return result;
    }
    if (hasStockfish() && stockfishAnalyse(board, milliseconds, result)) return result;
    result = Evaluation{};
    const auto ranked = rankMoves(board, 2);
    if (!ranked.empty()) {
        result.valid = true;
        result.cp = std::clamp(ranked.front().score, -10000, 10000);
        result.best = board.uci(ranked.front().move);
    }
    return result;
}

std::optional<Move> ComputerPlayer::fallbackMove(const Board& board, int elo) const {
    const int depth = elo < 900 ? 1 : (elo < 1650 ? 2 : 3);
    const std::vector<Candidate> ranked = rankMoves(board, depth);
    if (ranked.empty()) return std::nullopt;

    const std::size_t choices = elo < 550 ? std::min<std::size_t>(ranked.size(), 8) :
                                elo < 900 ? std::min<std::size_t>(ranked.size(), 4) :
                                elo < 1300 ? std::min<std::size_t>(ranked.size(), 2) : 1;
    const std::size_t pick = choices == 1 ? 0 : std::hash<std::string>{}(board.fen()) % choices;
    return ranked[pick].move;
}

}  // namespace chessforge
