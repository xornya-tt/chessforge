#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace chessforge {

enum class Color : unsigned char { None, White, Black };
enum class PieceType : unsigned char { None, Pawn, Knight, Bishop, Rook, Queen, King };

struct Piece {
    PieceType type = PieceType::None;
    Color color = Color::None;

    [[nodiscard]] bool empty() const { return type == PieceType::None; }
};

struct Move {
    int from = -1;
    int to = -1;  // for castling: the square the king ends up on (g- or c-file)
    PieceType promotion = PieceType::None;
    bool enPassant = false;
    bool castle = false;
    int rookFrom = -1;  // for castling: the square of the castling rook (any file in Chess960)

    [[nodiscard]] bool matches(int source, int destination) const {
        return from == source && to == destination;
    }
};

enum Castling : unsigned char {
    WhiteKingSide = 1 << 0,
    WhiteQueenSide = 1 << 1,
    BlackKingSide = 1 << 2,
    BlackQueenSide = 1 << 3,
};

enum class GameState {
    Playing,
    WhiteWon,
    BlackWon,
    DrawStalemate,
    DrawFiftyMove,
    DrawInsufficient,  // neither side can mate any more
    DrawRepetition,    // only reported by GameRecord (needs the history)
};

class Board {
public:
    Board();

    void reset();
    // Chess960 / Fischer random start position, index 0..959 (Scharnagl numbering, 518 = ordinary chess).
    void setupChess960(int index);
    [[nodiscard]] static std::string chess960BackRank(int index);  // e.g. "RNBQKBNR" for 518

    [[nodiscard]] Piece at(int square) const;
    [[nodiscard]] Color sideToMove() const { return side_; }
    [[nodiscard]] int enPassantSquare() const { return enPassant_; }
    [[nodiscard]] unsigned char castlingRights() const { return castling_; }
    [[nodiscard]] int halfmoveClock() const { return halfmove_; }
    [[nodiscard]] int fullmoveNumber() const { return fullmove_; }
    [[nodiscard]] bool chess960() const { return chess960_; }
    void setChess960(bool value) { chess960_ = value; }
    // Square of the rook that can still castle on that side, or -1.
    [[nodiscard]] int castleRookSquare(Color color, bool kingSide) const;

    [[nodiscard]] std::vector<Move> legalMoves() const;
    [[nodiscard]] std::vector<Move> legalMovesFrom(int square) const;
    [[nodiscard]] bool inCheck(Color side) const;
    [[nodiscard]] bool isSquareAttacked(int square, Color attacker) const;
    [[nodiscard]] GameState gameState() const;
    [[nodiscard]] bool insufficientMaterial() const;
    // A move from `from` to `to`. Castling can be given as the king's target square or as the rook's square.
    [[nodiscard]] std::optional<Move> findLegalMove(int from, int to, PieceType promotion = PieceType::Queen) const;
    [[nodiscard]] bool isCapture(const Move& move) const;

    bool makeMove(const Move& move);
    // The position after a move that is known to be legal (no validation, cheaper than makeMove).
    [[nodiscard]] Board applied(const Move& move) const { return after(move); }
    bool loadFen(const std::string& fen);
    [[nodiscard]] std::string fen() const;
    [[nodiscard]] std::string uciPosition() const { return fen(); }
    // Placement + side + castling + a *capturable* en passant square: equal keys mean equal positions.
    [[nodiscard]] std::string positionKey() const;

    // Notation. UCI castling is "e1g1" in ordinary chess and "king takes rook" ("e1h1") in Chess960.
    [[nodiscard]] std::string uci(const Move& move) const;
    [[nodiscard]] std::optional<Move> parseUci(const std::string& text) const;
    // Standard algebraic notation of a legal move of this position ("Nf3", "exd5", "O-O", "e8=Q+", "Qh5#").
    [[nodiscard]] std::string san(const Move& move) const;
    [[nodiscard]] std::optional<Move> parseSan(const std::string& text) const;

    [[nodiscard]] static int square(int file, int rank) { return rank * 8 + file; }
    [[nodiscard]] static int fileOf(int square) { return square & 7; }
    [[nodiscard]] static int rankOf(int square) { return square >> 3; }
    [[nodiscard]] static Color opposite(Color color);
    [[nodiscard]] static std::string algebraic(int square);
    [[nodiscard]] static int fromAlgebraic(const std::string& value);

private:
    std::array<Piece, 64> squares_{};
    Color side_ = Color::White;
    unsigned char castling_ = WhiteKingSide | WhiteQueenSide | BlackKingSide | BlackQueenSide;
    // Files of the castling rooks: [0] white king side, [1] white queen side, [2] black king side, [3] black queen side.
    std::array<int, 4> rookFile_{{7, 0, 7, 0}};
    bool chess960_ = false;
    int enPassant_ = -1;
    int halfmove_ = 0;
    int fullmove_ = 1;

    [[nodiscard]] std::vector<Move> pseudoLegalMoves(Color side) const;
    [[nodiscard]] Board after(const Move& move) const;
    void applyUnchecked(const Move& move);
    [[nodiscard]] static std::size_t rightIndex(Color color, bool kingSide) {
        return (color == Color::White ? 0U : 2U) + (kingSide ? 0U : 1U);
    }
};

[[nodiscard]] char pieceToFen(Piece piece);
[[nodiscard]] Piece pieceFromFen(char value);
[[nodiscard]] char pieceGlyph(Piece piece);
[[nodiscard]] int materialValue(PieceType type);

}  // namespace chessforge
