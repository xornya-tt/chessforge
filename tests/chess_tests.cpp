#include "chess.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <set>
#include <string>
#include <vector>

using chessforge::Board;
using chessforge::Color;
using chessforge::GameState;
using chessforge::Move;
using chessforge::PieceType;

namespace {

int failures = 0;

void check(bool condition, const std::string& what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

std::uint64_t perft(const Board& board, int depth) {
    if (depth == 0) return 1;
    const auto moves = board.legalMoves();
    if (depth == 1) return moves.size();
    std::uint64_t nodes = 0;
    for (const Move& move : moves) {
        Board next = board;
        next.makeMove(move);
        nodes += perft(next, depth - 1);
    }
    return nodes;
}

void checkPerft(const std::string& fen, const std::vector<std::uint64_t>& expected, const std::string& name, bool chess960 = false) {
    Board board;
    board.setChess960(chess960);
    if (!board.loadFen(fen)) {
        check(false, name + ": FEN rejected: " + fen);
        return;
    }
    for (std::size_t depth = 0; depth < expected.size(); ++depth) {
        const std::uint64_t nodes = perft(board, static_cast<int>(depth) + 1);
        check(nodes == expected[depth], name + " perft(" + std::to_string(depth + 1) + ") = " + std::to_string(nodes) + ", expected " + std::to_string(expected[depth]));
    }
}

int sq(const std::string& name) { return Board::fromAlgebraic(name); }

}  // namespace

int main() {
    // ---------------------------------------------------------------- ordinary chess
    Board board;
    check(board.legalMoves().size() == 20, "start position has 20 moves");

    check(board.loadFen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"), "castling FEN");
    check(board.findLegalMove(sq("e1"), sq("g1")).has_value(), "short castling by king target");
    check(board.findLegalMove(sq("e1"), sq("c1")).has_value(), "long castling by king target");
    check(board.findLegalMove(sq("e1"), sq("h1")).has_value(), "castling by selecting the rook");

    check(board.loadFen("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1"), "en passant FEN");
    const auto enPassant = board.findLegalMove(sq("e5"), sq("d6"));
    check(enPassant && enPassant->enPassant, "en passant");

    check(board.loadFen("8/P3k3/8/8/8/8/8/4K3 w - - 0 1"), "promotion FEN");
    const auto promotion = board.findLegalMove(sq("a7"), sq("a8"), PieceType::Knight);
    check(promotion && promotion->promotion == PieceType::Knight, "under-promotion");

    check(board.loadFen("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1"), "mate FEN");
    check(board.gameState() == GameState::WhiteWon, "checkmate is detected");

    // Rules that used to be missing.
    check(board.loadFen("8/8/8/8/8/5k2/8/5K2 w - - 0 1") && board.gameState() == GameState::DrawInsufficient, "K v K is a draw");
    check(board.loadFen("8/8/8/8/8/5k2/8/4BK2 w - - 0 1") && board.gameState() == GameState::DrawInsufficient, "K+B v K is a draw");
    check(board.loadFen("8/8/8/8/8/5k2/8/3NNK2 w - - 0 1") && board.gameState() == GameState::Playing, "K+N+N v K is not declared drawn");
    check(board.loadFen("8/8/8/8/8/5kb1/8/4BK2 w - - 0 1") && board.gameState() == GameState::DrawInsufficient, "bishops on the same colour are a draw");
    check(board.loadFen("8/8/8/8/8/5kb1/8/3B1K2 w - - 0 1") && board.gameState() == GameState::Playing, "bishops on different colours can still mate");
    check(board.loadFen("8/8/8/8/8/5k2/6P1/5K2 w - - 0 1") && board.gameState() == GameState::Playing, "a pawn is enough material");
    // Checkmate on the 100th half-move beats the fifty-move rule.
    check(board.loadFen("7k/6Q1/6K1/8/8/8/8/8 b - - 100 80") && board.gameState() == GameState::WhiteWon, "mate wins over the fifty-move rule");
    check(board.loadFen("4k3/8/8/8/8/8/8/R3K3 w - - 100 80") && board.gameState() == GameState::DrawFiftyMove, "fifty-move rule");
    check(!board.loadFen("8/8/8/8/8/8/8/8 w - - 0 1"), "FEN without kings is rejected");
    check(!board.loadFen("4k3/8/8/8/8/8/8/4K2P w - - 0 1"), "FEN with a pawn on the first rank is rejected");

    // Notation.
    board.reset();
    check(board.san(*board.parseUci("e2e4")) == "e4", "SAN of e4");
    check(board.parseSan("Nf3").has_value() && board.uci(*board.parseSan("Nf3")) == "g1f3", "parse Nf3");
    check(board.loadFen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"), "FEN");
    check(board.san(*board.parseUci("e1g1")) == "O-O", "SAN of short castling");
    check(board.san(*board.parseUci("e1c1")) == "O-O-O", "SAN of long castling");
    check(board.loadFen("4k3/8/8/8/8/8/8/R3K2R w - - 0 1") && board.san(*board.parseUci("a1a8")) == "Ra8+", "check marker");
    check(board.loadFen("6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1") && board.san(*board.parseUci("a1a8")) == "Ra8#", "mate marker");
    check(board.loadFen("4k3/8/8/8/8/8/8/R6R w - - 0 1") == false, "FEN without a white king is rejected");
    check(board.loadFen("4k3/8/8/8/8/8/4K3/R6R w - - 0 1") && board.parseSan("Rad1").has_value() && board.san(*board.parseSan("Rad1")) == "Rad1", "file disambiguation");
    check(board.loadFen("4k3/8/8/8/8/8/4K3/R6R w - - 0 1") && !board.parseSan("Rd1").has_value(), "an ambiguous SAN is not accepted");
    check(board.loadFen("4k3/8/8/8/8/R7/4K3/R7 w - - 0 1") && board.san(*board.parseUci("a1a2")) == "R1a2" && board.san(*board.parseUci("a3a2")) == "R3a2", "rank disambiguation");
    check(board.loadFen("4k3/8/8/8/8/8/p7/4K3 b - - 0 1") && board.san(*board.parseUci("a2a1q")) == "a1=Q+", "promotion SAN");
    check(board.loadFen("rnbqkbnr/ppp1pppp/8/3p4/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2") && board.san(*board.parseUci("e4d5")) == "exd5", "pawn capture SAN");

    // Position keys ignore the counters and impossible en passant squares.
    Board a;
    Board b;
    a.loadFen("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1");
    b.loadFen("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 5 9");
    check(a.positionKey() == b.positionKey(), "position key ignores counters and a non-capturable en passant square");

    // Perft of well-known positions guards the whole move generator.
    checkPerft("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", {20, 400, 8902, 197281}, "startpos");
    checkPerft("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", {48, 2039, 97862}, "kiwipete");
    checkPerft("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", {14, 191, 2812, 43238}, "position 3");
    checkPerft("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", {6, 264, 9467}, "position 4");
    checkPerft("rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", {44, 1486, 62379}, "position 5");
    checkPerft("r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", {46, 2079, 89890}, "position 6");

    // ---------------------------------------------------------------- Chess960
    check(Board::chess960BackRank(518) == "RNBQKBNR", "start position 518 is ordinary chess");
    check(Board::chess960BackRank(0) == "BBQNNRKR", "position 0");
    check(Board::chess960BackRank(959) == "RKRNNQBB", "position 959");
    std::set<std::string> distinct;
    bool wellFormed = true;
    for (int index = 0; index < 960; ++index) {
        const std::string rank = Board::chess960BackRank(index);
        distinct.insert(rank);
        const auto bishopA = rank.find('B');
        const auto bishopB = rank.rfind('B');
        const auto king = rank.find('K');
        const auto rookA = rank.find('R');
        const auto rookB = rank.rfind('R');
        wellFormed = wellFormed && std::count(rank.begin(), rank.end(), 'N') == 2 && std::count(rank.begin(), rank.end(), 'Q') == 1 &&
                     bishopA != bishopB && ((bishopA ^ bishopB) & 1U) == 1U && rookA < king && king < rookB;
    }
    check(distinct.size() == 960, "960 different start positions");
    check(wellFormed, "every start position has bishops on both colours and the king between the rooks");

    board.setupChess960(518);
    Board standard;
    check(board.chess960(), "Chess960 flag is set");
    check(board.legalMoves().size() == 20, "Chess960 start 518 has 20 moves");
    check(board.uciPosition().substr(0, 43) == standard.uciPosition().substr(0, 43), "518 is the same placement as ordinary chess");

    // Same numbers as ordinary chess when the 960 code path plays an ordinary position.
    checkPerft("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w HAha - 0 1", {20, 400, 8902, 197281}, "960 code path, startpos", true);
    checkPerft("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w HAha - 0 1", {48, 2039, 97862}, "960 code path, kiwipete", true);

    // Known Chess960 perft positions.
    checkPerft("bqnb1rkr/pp3ppp/3ppn2/2p5/5P2/P2P4/NPP1P1PP/BQ1BNRKR w HFhf - 2 9", {21, 528, 12189, 326672}, "960 #1");
    checkPerft("2nnrbkr/p1qppppp/8/1ppb4/6PP/3PP3/PPP2P2/BQNNRBKR w HEhe - 1 9", {21, 807, 18002}, "960 #2");
    checkPerft("b1q1rrkb/pppppppp/3nn3/8/P7/1PPP4/4PPPP/BQNNRKRB w GE - 1 9", {20, 479, 10471, 273318}, "960 #3");
    checkPerft("qbbnnrkr/2pp2pp/p7/1p2pp2/8/P3PP2/1PPP1KPP/QBBNNR1R w hf - 0 9", {22, 593, 13440}, "960 #4");
    checkPerft("1nbbnrkr/p1p1ppp1/3p4/1p3P1p/3Pq2P/8/PPP1P1P1/QNBBNRKR w HFhf - 0 9", {28, 1120, 31058}, "960 #5");
    checkPerft("qnbnr1kr/ppp1b1pp/4p3/3p1p2/8/2NPP3/PPP1BPPP/QNB1R1KR w HEhe - 1 9", {29, 899, 26578}, "960 #6");

    // Castling details of Chess960.
    check(board.loadFen("4k3/8/8/8/8/8/8/1R1K3R w HB - 0 1"), "960 castling FEN");
    check(board.chess960(), "file letters switch Chess960 on");
    {
        // c1 is also an ordinary king step, so castling is chosen by clicking the rook.
        const auto ordinary = board.findLegalMove(sq("d1"), sq("c1"));
        check(ordinary && !ordinary->castle, "a king step to the castling target square stays an ordinary move");
        const auto longCastle = board.findLegalMove(sq("d1"), sq("b1"));
        check(longCastle && longCastle->castle && longCastle->to == sq("c1"), "queen-side castling with a b-file rook");
        board.makeMove(*longCastle);
        check(board.at(sq("c1")).type == PieceType::King && board.at(sq("d1")).type == PieceType::Rook && board.at(sq("b1")).empty(), "king c1 and rook d1 after O-O-O");
    }
    check(board.loadFen("4k3/8/8/8/8/8/8/1R1K3R w HB - 0 1"), "FEN again");
    {
        const auto shortCastle = board.parseUci("d1h1");
        check(shortCastle && shortCastle->castle && shortCastle->to == sq("g1"), "UCI king-takes-rook notation is understood");
        check(board.uci(*shortCastle) == "d1h1", "UCI castling is written as king takes rook");
        check(board.san(*shortCastle) == "O-O", "SAN of short castling");
        board.makeMove(*shortCastle);
        check(board.at(sq("g1")).type == PieceType::King && board.at(sq("f1")).type == PieceType::Rook, "king g1 and rook f1 after O-O");
        check(board.fen().find(" b ") != std::string::npos, "black is to move after castling");
    }
    // King and rook swap squares: king f1, rook g1 -> king g1, rook f1.
    check(board.loadFen("4k3/8/8/8/8/8/8/5KR1 w G - 0 1") && board.parseUci("f1g1").has_value() && board.parseUci("f1g1")->castle, "king and rook swap");
    {
        board.makeMove(*board.parseUci("f1g1"));
        check(board.at(sq("g1")).type == PieceType::King && board.at(sq("f1")).type == PieceType::Rook, "swap result");
    }
    // The king is already on its target square: castling is chosen by clicking the rook.
    check(board.loadFen("4k3/8/8/8/8/8/8/6KR w H - 0 1") && board.findLegalMove(sq("g1"), sq("h1")).has_value(), "rook click triggers castling when the king already stands on its target");
    {
        const auto stay = board.findLegalMove(sq("g1"), sq("h1"));
        board.makeMove(*stay);
        check(board.at(sq("g1")).type == PieceType::King && board.at(sq("f1")).type == PieceType::Rook && board.at(sq("h1")).empty(), "king stays on g1, rook goes to f1");
    }
    // Castling through an attacked square is illegal, also with the rook attacked it is fine.
    board.setChess960(false);
    check(board.loadFen("4k3/8/8/8/8/8/5r2/4K2R w K - 0 1") && !board.chess960() && !board.parseUci("e1g1").has_value(), "no castling across an attacked square");
    check(board.loadFen("4k2r/8/8/8/8/8/8/4K2R w K - 0 1") && board.parseUci("e1g1").has_value(), "an attacked rook does not prevent castling");
    check(board.loadFen("4k3/8/8/8/8/8/8/4K2R w K - 0 1") && board.parseUci("e1g1").has_value() && board.uci(*board.parseUci("e1h1")) == "e1g1", "ordinary chess writes castling as e1g1");
    // A rook that left its square loses the right; capturing it as well.
    check(board.loadFen("4k3/8/8/8/8/8/8/R3K2R w KQ - 0 1"), "rights FEN");
    board.makeMove(*board.parseUci("h1h2"));
    check((board.castlingRights() & chessforge::WhiteKingSide) == 0 && (board.castlingRights() & chessforge::WhiteQueenSide) != 0, "moving the h-rook ends only king-side castling");
    // FEN round trip of Chess960 positions.
    board.setupChess960(300);
    Board copy;
    check(copy.loadFen(board.fen()) && copy.fen() == board.fen() && copy.chess960(), "Chess960 FEN round trip");
    // A full random-ish game must never break the rules engine.
    for (int index : {0, 123, 518, 777, 959}) {
        Board game;
        game.setupChess960(index);
        int plies = 0;
        while (game.gameState() == GameState::Playing && plies < 120) {
            const auto moves = game.legalMoves();
            const Move& pick = moves[static_cast<std::size_t>((plies * 7 + index) % static_cast<int>(moves.size()))];
            const std::string text = game.uci(pick);
            const auto parsed = game.parseUci(text);
            check(parsed.has_value() && parsed->from == pick.from && parsed->to == pick.to && parsed->castle == pick.castle, "UCI round trip in a game of position " + std::to_string(index));
            const auto sanText = game.san(pick);
            const auto parsedSan = game.parseSan(sanText);
            check(parsedSan.has_value() && parsedSan->from == pick.from && parsedSan->to == pick.to, "SAN round trip: " + sanText);
            Board reloaded;
            reloaded.setChess960(true);
            check(reloaded.loadFen(game.fen()) && reloaded.legalMoves().size() == moves.size(), "FEN reload keeps the legal moves");
            game.makeMove(pick);
            ++plies;
        }
    }

    if (failures == 0) std::cout << "Chess rules tests passed\n";
    return failures == 0 ? 0 : 1;
}
