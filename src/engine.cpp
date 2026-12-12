#include "engine.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <random>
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

using Clock = std::chrono::steady_clock;

// ---------------------------------------------------------------------------------------------
// Built-in engine: negamax with alpha-beta, quiescence search and piece-square tables.
// ---------------------------------------------------------------------------------------------

constexpr int Infinity = 32000;
constexpr int MateValue = 30000;

constexpr std::array<int, 64> PawnTable{{
    0, 0, 0, 0, 0, 0, 0, 0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
    5, 5, 10, 25, 25, 10, 5, 5,
    0, 0, 0, 20, 20, 0, 0, 0,
    5, -5, -10, 0, 0, -10, -5, 5,
    5, 10, 10, -20, -20, 10, 10, 5,
    0, 0, 0, 0, 0, 0, 0, 0}};
constexpr std::array<int, 64> KnightTable{{
    -50, -40, -30, -30, -30, -30, -40, -50,
    -40, -20, 0, 0, 0, 0, -20, -40,
    -30, 0, 10, 15, 15, 10, 0, -30,
    -30, 5, 15, 20, 20, 15, 5, -30,
    -30, 0, 15, 20, 20, 15, 0, -30,
    -30, 5, 10, 15, 15, 10, 5, -30,
    -40, -20, 0, 5, 5, 0, -20, -40,
    -50, -40, -30, -30, -30, -30, -40, -50}};
constexpr std::array<int, 64> BishopTable{{
    -20, -10, -10, -10, -10, -10, -10, -20,
    -10, 0, 0, 0, 0, 0, 0, -10,
    -10, 0, 5, 10, 10, 5, 0, -10,
    -10, 5, 5, 10, 10, 5, 5, -10,
    -10, 0, 10, 10, 10, 10, 0, -10,
    -10, 10, 10, 10, 10, 10, 10, -10,
    -10, 5, 0, 0, 0, 0, 5, -10,
    -20, -10, -10, -10, -10, -10, -10, -20}};
constexpr std::array<int, 64> RookTable{{
    0, 0, 0, 0, 0, 0, 0, 0,
    5, 10, 10, 10, 10, 10, 10, 5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    0, 0, 0, 5, 5, 0, 0, 0}};
constexpr std::array<int, 64> QueenTable{{
    -20, -10, -10, -5, -5, -10, -10, -20,
    -10, 0, 0, 0, 0, 0, 0, -10,
    -10, 0, 5, 5, 5, 5, 0, -10,
    -5, 0, 5, 5, 5, 5, 0, -5,
    0, 0, 5, 5, 5, 5, 0, -5,
    -10, 5, 5, 5, 5, 5, 0, -10,
    -10, 0, 5, 0, 0, 0, 0, -10,
    -20, -10, -10, -5, -5, -10, -10, -20}};
constexpr std::array<int, 64> KingTable{{
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -20, -30, -30, -40, -40, -30, -30, -20,
    -10, -20, -20, -20, -20, -20, -20, -10,
    20, 20, 0, 0, 0, 0, 20, 20,
    20, 30, 10, 0, 0, 10, 30, 20}};

int pieceSquareValue(Piece piece, int square, bool endgame) {
    const int file = Board::fileOf(square);
    const int rank = Board::rankOf(square);
    // Tables are written from White's point of view with rank 8 first.
    const std::size_t index = static_cast<std::size_t>(piece.color == Color::White ? (7 - rank) * 8 + file : rank * 8 + file);
    switch (piece.type) {
        case PieceType::Pawn: return PawnTable[index];
        case PieceType::Knight: return KnightTable[index];
        case PieceType::Bishop: return BishopTable[index];
        case PieceType::Rook: return RookTable[index];
        case PieceType::Queen: return QueenTable[index];
        case PieceType::King: {
            if (!endgame) return KingTable[index];
            const int centreFile = std::min(file, 7 - file);
            const int centreRank = std::min(rank, 7 - rank);
            return (centreFile + centreRank) * 10 - 20;
        }
        case PieceType::None: return 0;
    }
    return 0;
}

// Static evaluation in centipawns from the point of view of the side to move.
int evaluate(const Board& board) {
    int material = 0;
    bool queens = false;
    int minor = 0;
    for (int square = 0; square < 64; ++square) {
        const Piece piece = board.at(square);
        if (piece.type == PieceType::Queen) queens = true;
        if (piece.type == PieceType::Rook) minor += 2;
        if (piece.type == PieceType::Bishop || piece.type == PieceType::Knight) minor += 1;
    }
    const bool endgame = !queens || minor <= 4;
    for (int square = 0; square < 64; ++square) {
        const Piece piece = board.at(square);
        if (piece.empty()) continue;
        const int value = (piece.type == PieceType::King ? 0 : materialValue(piece.type)) + pieceSquareValue(piece, square, endgame);
        material += piece.color == Color::White ? value : -value;
    }
    return board.sideToMove() == Color::White ? material : -material;
}

class Searcher {
public:
    explicit Searcher(int milliseconds) : deadline_(Clock::now() + std::chrono::milliseconds(milliseconds)) {}

    [[nodiscard]] bool stopped() const { return stop_; }

    int negamax(const Board& board, int depth, int alpha, int beta, int ply) {
        if (stop_) return 0;
        if ((++nodes_ & 255U) == 0U && Clock::now() >= deadline_) { stop_ = true; return 0; }
        if (ply > 0 && (board.insufficientMaterial() || board.halfmoveClock() >= 100)) return 0;
        if (depth <= 0) return quiesce(board, alpha, beta, ply, 0);
        std::vector<Move> moves = board.legalMoves();
        if (moves.empty()) return board.inCheck(board.sideToMove()) ? -MateValue + ply : 0;
        order(board, moves);
        int best = -Infinity;
        for (const Move& move : moves) {
            const int score = -negamax(board.applied(move), depth - 1, -beta, -alpha, ply + 1);
            if (stop_) return 0;
            best = std::max(best, score);
            alpha = std::max(alpha, score);
            if (alpha >= beta) break;
        }
        return best;
    }

    void order(const Board& board, std::vector<Move>& moves) const {
        const auto weight = [&](const Move& move) {
            int value = 0;
            if (board.isCapture(move)) {
                const Piece victim = move.enPassant ? Piece{PieceType::Pawn, Color::None} : board.at(move.to);
                value += 10 * materialValue(victim.type) - materialValue(board.at(move.from).type) / 10 + 1000;
            }
            if (move.promotion != PieceType::None) value += materialValue(move.promotion);
            return value;
        };
        std::stable_sort(moves.begin(), moves.end(), [&](const Move& left, const Move& right) { return weight(left) > weight(right); });
    }

private:
    Clock::time_point deadline_;
    std::uint64_t nodes_ = 0;
    bool stop_ = false;

    int quiesce(const Board& board, int alpha, int beta, int ply, int qdepth) {
        if (stop_) return 0;
        if ((++nodes_ & 255U) == 0U && Clock::now() >= deadline_) { stop_ = true; return 0; }
        const bool check = board.inCheck(board.sideToMove());
        int best = -Infinity;
        if (!check) {
            best = evaluate(board);
            if (best >= beta) return best;
            alpha = std::max(alpha, best);
            if (qdepth >= 6) return best;
        }
        std::vector<Move> moves = board.legalMoves();
        if (moves.empty()) return check ? -MateValue + ply : 0;
        order(board, moves);
        for (const Move& move : moves) {
            if (!check && !board.isCapture(move) && move.promotion == PieceType::None) continue;
            if (check && qdepth >= 2 && !board.isCapture(move)) continue;  // keep check evasions bounded
            const int score = -quiesce(board.applied(move), -beta, -alpha, ply + 1, qdepth + 1);
            if (stop_) return 0;
            best = std::max(best, score);
            alpha = std::max(alpha, score);
            if (alpha >= beta) break;
        }
        return best == -Infinity ? evaluate(board) : best;
    }
};

Score toScore(int value) {
    Score score;
    if (value >= MateValue - 200) {
        score.isMate = true;
        score.mateIn = (MateValue - value + 1) / 2;
    } else if (value <= -MateValue + 200) {
        score.isMate = true;
        score.mateIn = -((value + MateValue) / 2);
    } else {
        score.cp = value;
    }
    return score;
}

struct RootScore {
    Move move;
    int score;
};

// Exact score of every root move at a fixed depth (used to pick a deliberately imperfect move).
std::vector<RootScore> scoreRootMoves(const Board& board, int depth, int milliseconds) {
    Searcher searcher(milliseconds);
    std::vector<Move> moves = board.legalMoves();
    searcher.order(board, moves);
    std::vector<RootScore> scored;
    for (const Move& move : moves) {
        const int score = -searcher.negamax(board.applied(move), depth - 1, -Infinity, Infinity, 1);
        if (searcher.stopped() && !scored.empty()) break;
        scored.push_back({move, score});
    }
    std::sort(scored.begin(), scored.end(), [](const RootScore& left, const RootScore& right) { return left.score > right.score; });
    return scored;
}

#ifdef __linux__
// ---------------------------------------------------------------------------------------------
// A running Stockfish process spoken to over pipes (UCI).
// ---------------------------------------------------------------------------------------------

class UciSession {
public:
    explicit UciSession(const std::filesystem::path& binary) {
        int toChild[2]{-1, -1};
        int fromChild[2]{-1, -1};
        if (pipe2(toChild, O_CLOEXEC) != 0) return;
        if (pipe2(fromChild, O_CLOEXEC) != 0) {
            close(toChild[0]);
            close(toChild[1]);
            return;
        }
        const std::string path = binary.string();
        pid_ = fork();
        if (pid_ == 0) {
            dup2(toChild[0], STDIN_FILENO);
            dup2(fromChild[1], STDOUT_FILENO);
            dup2(fromChild[1], STDERR_FILENO);
            execl(path.c_str(), "stockfish", static_cast<char*>(nullptr));
            _exit(127);
        }
        close(toChild[0]);
        close(fromChild[1]);
        if (pid_ < 0) {
            close(toChild[1]);
            close(fromChild[0]);
            pid_ = -1;
            return;
        }
        in_ = toChild[1];
        out_ = fromChild[0];
        if (send("uci") && expect("uciok", 8000)) {
            // Two threads and a small hash suit a handheld; Stockfish adapts to what the CPU offers.
            send("setoption name Threads value 2");
            send("setoption name Hash value 32");
            ready_ = sync(15000);
        }
    }

    ~UciSession() {
        if (in_ >= 0) {
            send("quit");
            close(in_);
        }
        if (out_ >= 0) close(out_);
        if (pid_ > 0) {
            int status = 0;
            for (int attempt = 0; attempt < 20; ++attempt) {
                if (waitpid(pid_, &status, WNOHANG) != 0) return;
                usleep(10000);
            }
            kill(pid_, SIGKILL);
            waitpid(pid_, &status, 0);
        }
    }

    UciSession(const UciSession&) = delete;
    UciSession& operator=(const UciSession&) = delete;

    [[nodiscard]] bool ready() const { return ready_ && !broken_; }
    void markBroken() { broken_ = true; }

    bool send(const std::string& line) {
        if (in_ < 0) return false;
        const std::string text = line + "\n";
        const char* data = text.data();
        std::size_t left = text.size();
        while (left > 0) {
            const ssize_t written = write(in_, data, left);
            if (written <= 0) {
                broken_ = true;
                return false;
            }
            data += written;
            left -= static_cast<std::size_t>(written);
        }
        return true;
    }

    std::optional<std::string> readLine(int timeoutMs) {
        const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
        for (;;) {
            const std::size_t newline = buffer_.find('\n');
            if (newline != std::string::npos) {
                std::string line = buffer_.substr(0, newline);
                buffer_.erase(0, newline + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                return line;
            }
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
            if (remaining <= 0 || out_ < 0) return std::nullopt;
            pollfd descriptor{out_, POLLIN, 0};
            const int result = poll(&descriptor, 1, static_cast<int>(remaining));
            if (result < 0 && errno == EINTR) continue;
            if (result <= 0) return std::nullopt;
            char chunk[4096];
            const ssize_t received = read(out_, chunk, sizeof chunk);
            if (received <= 0) {
                broken_ = true;
                return std::nullopt;
            }
            buffer_.append(chunk, static_cast<std::size_t>(received));
        }
    }

    bool expect(const std::string& exact, int timeoutMs) {
        const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
        for (;;) {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
            if (remaining <= 0) return false;
            const auto line = readLine(static_cast<int>(remaining));
            if (!line) return false;
            if (*line == exact) return true;
        }
    }

    bool sync(int timeoutMs) { return send("isready") && expect("readyok", timeoutMs); }

    // Sends `setoption` only when the value changed.
    bool option(const std::string& name, const std::string& value) {
        auto found = options_.find(name);
        if (found != options_.end() && found->second == value) return true;
        options_[name] = value;
        return send("setoption name " + name + " value " + value);
    }

private:
    pid_t pid_ = -1;
    int in_ = -1;
    int out_ = -1;
    bool ready_ = false;
    bool broken_ = false;
    std::string buffer_;
    std::map<std::string, std::string> options_;
};

// Fills `result` from a UCI "info ... score ... pv ..." line (only complete lines, not bounds).
void parseInfo(const std::string& line, SearchResult& result) {
    if (line.rfind("info ", 0) != 0 || line.find(" score ") == std::string::npos) return;
    if (line.find(" lowerbound") != std::string::npos || line.find(" upperbound") != std::string::npos) return;
    std::istringstream parser(line);
    std::string token;
    Score score;
    int depth = result.depth;
    bool haveScore = false;
    while (parser >> token) {
        if (token == "depth") parser >> depth;
        else if (token == "score") {
            std::string kind;
            int value = 0;
            if (parser >> kind >> value) {
                if (kind == "cp") { score.cp = value; score.isMate = false; haveScore = true; }
                else if (kind == "mate") { score.isMate = true; score.mateIn = value; haveScore = true; }
            }
        } else if (token == "pv") break;
    }
    if (haveScore) {
        result.score = score;
        result.depth = depth;
    }
}
#endif

}  // namespace

// ---------------------------------------------------------------------------------------------

struct ComputerPlayer::Impl {
    std::filesystem::path path;
    mutable std::mutex lock;
#ifdef __linux__
    std::unique_ptr<UciSession> session;
    bool failedToStart = false;

    UciSession* ensure() {
        if (session && !session->ready()) session.reset();
        if (!session && !failedToStart) {
            session = std::make_unique<UciSession>(path);
            if (!session->ready()) {
                session.reset();
                failedToStart = true;  // a binary that does not start is not retried on every move
            }
        }
        return session.get();
    }

    // Runs one search. `elo` limits the playing strength; without it Stockfish plays at full strength.
    std::optional<SearchResult> search(const Board& board, int milliseconds, std::optional<int> elo) {
        UciSession* engine = ensure();
        if (engine == nullptr) return std::nullopt;
        bool ok = engine->option("UCI_Chess960", board.chess960() ? "true" : "false");
        if (elo) {
            ok = ok && engine->option("UCI_LimitStrength", "true") && engine->option("UCI_Elo", std::to_string(std::clamp(*elo, 1320, 3190)));
        } else {
            ok = ok && engine->option("UCI_LimitStrength", "false");
        }
        ok = ok && engine->sync(5000);
        const int time = std::clamp(milliseconds, 50, 10000);
        ok = ok && engine->send("position fen " + board.uciPosition()) && engine->send("go movetime " + std::to_string(time));
        SearchResult result;
        result.stockfish = true;
        bool finished = false;
        while (ok) {
            const auto line = engine->readLine(time + 4000);
            if (!line) break;
            if (line->rfind("bestmove ", 0) == 0) {
                std::istringstream parser(*line);
                std::string tag;
                std::string text;
                parser >> tag >> text;
                if (text != "(none)") result.best = board.parseUci(text);
                finished = true;
                break;
            }
            parseInfo(*line, result);
        }
        if (!finished) {
            engine->markBroken();  // restarted on the next request
            return std::nullopt;
        }
        return result;
    }
#endif
};

ComputerPlayer::ComputerPlayer(std::filesystem::path stockfishPath) : impl_(std::make_unique<Impl>()) {
    impl_->path = std::move(stockfishPath);
#ifdef __linux__
    signal(SIGPIPE, SIG_IGN);  // a crashed engine must not kill the game
#endif
}

ComputerPlayer::~ComputerPlayer() = default;

bool ComputerPlayer::hasStockfish() const {
    std::error_code error;
    return std::filesystem::is_regular_file(impl_->path, error);
}

namespace {

std::optional<Move> weakenedMove(const Board& board, int elo, int milliseconds) {
    const int depth = elo < 800 ? 1 : (elo < 1500 ? 2 : (elo < 2200 ? 3 : 4));
    const auto scored = scoreRootMoves(board, depth, std::max(400, milliseconds * 4));
    if (scored.empty()) return std::nullopt;
    const std::size_t choices = std::min<std::size_t>(scored.size(), elo < 550 ? 8 : elo < 800 ? 5 : elo < 1100 ? 3 : elo < 1320 ? 2 : 1);
    if (choices == 1) return scored.front().move;
    static std::mt19937 random(std::random_device{}());
    const double u = std::uniform_real_distribution<double>(0.0, 1.0)(random);
    const std::size_t pick = std::min(choices - 1, static_cast<std::size_t>(u * u * static_cast<double>(choices)));
    return scored[pick].move;
}

}  // namespace

std::optional<Move> ComputerPlayer::chooseMove(const Board& board, int elo, int milliseconds) const {
#ifdef __linux__
    if (elo >= 1320 && hasStockfish()) {
        std::lock_guard<std::mutex> guard(impl_->lock);
        if (const auto result = impl_->search(board, milliseconds, elo)) {
            if (result->best) return result->best;
        }
    }
#endif
    return weakenedMove(board, elo, milliseconds);
}

std::optional<SearchResult> ComputerPlayer::analyse(const Board& board, int milliseconds) const {
    if (board.legalMoves().empty()) {
        SearchResult over;
        if (board.inCheck(board.sideToMove())) {
            over.score.isMate = true;
            over.score.mateIn = 0;  // already mated: the worst value
            over.score.cp = -Score::MateCp;
        }
        return over;
    }
#ifdef __linux__
    if (hasStockfish()) {
        std::lock_guard<std::mutex> guard(impl_->lock);
        if (auto result = impl_->search(board, milliseconds, std::nullopt)) {
            if (result->best) return result;
        }
    }
#endif
    return builtinSearch(board, 4, std::max(150, milliseconds));
}

SearchResult builtinSearch(const Board& board, int maxDepth, int milliseconds) {
    SearchResult result;
    std::vector<Move> moves = board.legalMoves();
    if (moves.empty()) {
        if (board.inCheck(board.sideToMove())) result.score = toScore(-MateValue);
        return result;
    }
    Searcher searcher(milliseconds);
    searcher.order(board, moves);
    result.best = moves.front();
    int bestScore = 0;
    for (int depth = 1; depth <= maxDepth; ++depth) {
        int alpha = -Infinity;
        std::optional<Move> iterationBest;
        int iterationScore = -Infinity;
        for (const Move& move : moves) {
            const int score = -searcher.negamax(board.applied(move), depth - 1, -Infinity, -alpha, 1);
            if (searcher.stopped()) break;
            if (score > iterationScore) {
                iterationScore = score;
                iterationBest = move;
                alpha = std::max(alpha, score);
            }
        }
        if (searcher.stopped()) break;  // the unfinished iteration is thrown away
        result.best = iterationBest;
        bestScore = iterationScore;
        result.depth = depth;
        // Search the best move first on the next iteration.
        const auto found = std::find_if(moves.begin(), moves.end(), [&](const Move& move) { return iterationBest && move.from == iterationBest->from && move.to == iterationBest->to && move.promotion == iterationBest->promotion && move.castle == iterationBest->castle; });
        if (found != moves.end()) std::rotate(moves.begin(), found, found + 1);
        if (std::abs(bestScore) >= MateValue - 100) break;
    }
    result.score = toScore(bestScore);
    return result;
}

}  // namespace chessforge
