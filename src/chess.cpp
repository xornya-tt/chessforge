#include "chess.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace chessforge {
namespace {

constexpr bool inside(int file, int rank) {
    return file >= 0 && file < 8 && rank >= 0 && rank < 8;
}

bool sameColor(Piece piece, Color color) {
    return !piece.empty() && piece.color == color;
}

}  // namespace

Color Board::opposite(Color color) {
    return color == Color::White ? Color::Black : Color::White;
}

char pieceToFen(Piece piece) {
    char result = ' ';
    switch (piece.type) {
        case PieceType::Pawn: result = 'p'; break;
        case PieceType::Knight: result = 'n'; break;
        case PieceType::Bishop: result = 'b'; break;
        case PieceType::Rook: result = 'r'; break;
        case PieceType::Queen: result = 'q'; break;
        case PieceType::King: result = 'k'; break;
        case PieceType::None: return ' ';
    }
    return piece.color == Color::White ? static_cast<char>(std::toupper(result)) : result;
}

Piece pieceFromFen(char value) {
    const Color color = std::isupper(static_cast<unsigned char>(value)) ? Color::White : Color::Black;
    switch (static_cast<char>(std::tolower(static_cast<unsigned char>(value)))) {
        case 'p': return {PieceType::Pawn, color};
        case 'n': return {PieceType::Knight, color};
        case 'b': return {PieceType::Bishop, color};
        case 'r': return {PieceType::Rook, color};
        case 'q': return {PieceType::Queen, color};
        case 'k': return {PieceType::King, color};
        default: return {};
    }
}

char pieceGlyph(Piece piece) {
    if (piece.empty()) return ' ';
    return pieceToFen(piece);
}

int materialValue(PieceType type) {
    switch (type) {
        case PieceType::Pawn: return 100;
        case PieceType::Knight: return 320;
        case PieceType::Bishop: return 330;
        case PieceType::Rook: return 500;
        case PieceType::Queen: return 900;
        case PieceType::King: return 20000;
        case PieceType::None: return 0;
    }
    return 0;
}

Board::Board() {
    reset();
}

void Board::reset() {
    squares_.fill({});
    constexpr PieceType backRank[] = {
        PieceType::Rook, PieceType::Knight, PieceType::Bishop, PieceType::Queen,
        PieceType::King, PieceType::Bishop, PieceType::Knight, PieceType::Rook
    };
    for (int file = 0; file < 8; ++file) {
        squares_[square(file, 0)] = {backRank[file], Color::White};
        squares_[square(file, 1)] = {PieceType::Pawn, Color::White};
        squares_[square(file, 6)] = {PieceType::Pawn, Color::Black};
        squares_[square(file, 7)] = {backRank[file], Color::Black};
    }
    side_ = Color::White;
    castling_ = WhiteKingSide | WhiteQueenSide | BlackKingSide | BlackQueenSide;
    rookFile_ = {7, 0, 7, 0};
    chess960_ = false;
    enPassant_ = -1;
    halfmove_ = 0;
    fullmove_ = 1;
}

Piece Board::at(int squareIndex) const {
    if (squareIndex < 0 || squareIndex >= 64) return {};
    return squares_[static_cast<std::size_t>(squareIndex)];
}

std::string Board::algebraic(int squareIndex) {
    if (squareIndex < 0 || squareIndex >= 64) return "-";
    std::string result;
    result += static_cast<char>('a' + fileOf(squareIndex));
    result += static_cast<char>('1' + rankOf(squareIndex));
    return result;
}

int Board::fromAlgebraic(const std::string& value) {
    if (value.size() != 2 || value[0] < 'a' || value[0] > 'h' || value[1] < '1' || value[1] > '8') return -1;
    return square(value[0] - 'a', value[1] - '1');
}

bool Board::isSquareAttacked(int target, Color attacker) const {
    const int file = fileOf(target);
    const int rank = rankOf(target);

    const int pawnSourceRank = rank + (attacker == Color::White ? -1 : 1);
    for (const int sourceFile : {file - 1, file + 1}) {
        if (inside(sourceFile, pawnSourceRank)) {
            const Piece piece = at(square(sourceFile, pawnSourceRank));
            if (piece.type == PieceType::Pawn && piece.color == attacker) return true;
        }
    }

    constexpr int knightOffsets[][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
    for (const auto& offset : knightOffsets) {
        const int sourceFile = file + offset[0];
        const int sourceRank = rank + offset[1];
        if (inside(sourceFile, sourceRank)) {
            const Piece piece = at(square(sourceFile, sourceRank));
            if (piece.type == PieceType::Knight && piece.color == attacker) return true;
        }
    }

    constexpr int diagonal[][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};
    for (const auto& direction : diagonal) {
        int sourceFile = file + direction[0];
        int sourceRank = rank + direction[1];
        while (inside(sourceFile, sourceRank)) {
            const Piece piece = at(square(sourceFile, sourceRank));
            if (!piece.empty()) {
                if (piece.color == attacker && (piece.type == PieceType::Bishop || piece.type == PieceType::Queen)) return true;
                break;
            }
            sourceFile += direction[0];
            sourceRank += direction[1];
        }
    }

    constexpr int straight[][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& direction : straight) {
        int sourceFile = file + direction[0];
        int sourceRank = rank + direction[1];
        while (inside(sourceFile, sourceRank)) {
            const Piece piece = at(square(sourceFile, sourceRank));
            if (!piece.empty()) {
                if (piece.color == attacker && (piece.type == PieceType::Rook || piece.type == PieceType::Queen)) return true;
                break;
            }
            sourceFile += direction[0];
            sourceRank += direction[1];
        }
    }

    for (int fileOffset = -1; fileOffset <= 1; ++fileOffset) {
        for (int rankOffset = -1; rankOffset <= 1; ++rankOffset) {
            if (fileOffset == 0 && rankOffset == 0) continue;
            const int sourceFile = file + fileOffset;
            const int sourceRank = rank + rankOffset;
            if (inside(sourceFile, sourceRank)) {
                const Piece piece = at(square(sourceFile, sourceRank));
                if (piece.type == PieceType::King && piece.color == attacker) return true;
            }
        }
    }
    return false;
}

bool Board::inCheck(Color side) const {
    for (int index = 0; index < 64; ++index) {
        const Piece piece = squares_[static_cast<std::size_t>(index)];
        if (piece.type == PieceType::King && piece.color == side) return isSquareAttacked(index, opposite(side));
    }
    return true;
}

std::vector<Move> Board::pseudoLegalMoves(Color side) const {
    std::vector<Move> moves;
    const auto addMove = [&](int from, int to, PieceType promotion = PieceType::None, bool ep = false, bool castle = false, int rookFrom = -1) {
        moves.push_back({from, to, promotion, ep, castle, rookFrom});
    };

    for (int from = 0; from < 64; ++from) {
        const Piece piece = squares_[static_cast<std::size_t>(from)];
        if (piece.color != side) continue;
        const int file = fileOf(from);
        const int rank = rankOf(from);

        if (piece.type == PieceType::Pawn) {
            const int direction = side == Color::White ? 1 : -1;
            const int startRank = side == Color::White ? 1 : 6;
            const int promotionRank = side == Color::White ? 7 : 0;
            const int oneRank = rank + direction;
            if (inside(file, oneRank) && at(square(file, oneRank)).empty()) {
                if (oneRank == promotionRank) {
                    for (const PieceType promotion : {PieceType::Queen, PieceType::Rook, PieceType::Bishop, PieceType::Knight}) addMove(from, square(file, oneRank), promotion);
                } else {
                    addMove(from, square(file, oneRank));
                    const int twoRank = rank + 2 * direction;
                    if (rank == startRank && at(square(file, twoRank)).empty()) addMove(from, square(file, twoRank));
                }
            }
            for (const int targetFile : {file - 1, file + 1}) {
                const int targetRank = rank + direction;
                if (!inside(targetFile, targetRank)) continue;
                const int to = square(targetFile, targetRank);
                const Piece target = at(to);
                if (!target.empty() && target.color != side) {
                    if (targetRank == promotionRank) {
                        for (const PieceType promotion : {PieceType::Queen, PieceType::Rook, PieceType::Bishop, PieceType::Knight}) addMove(from, to, promotion);
                    } else {
                        addMove(from, to);
                    }
                }
                if (to == enPassant_) addMove(from, to, PieceType::None, true);
            }
            continue;
        }

        if (piece.type == PieceType::Knight) {
            constexpr int offsets[][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
            for (const auto& offset : offsets) {
                const int targetFile = file + offset[0];
                const int targetRank = rank + offset[1];
                if (!inside(targetFile, targetRank)) continue;
                const int to = square(targetFile, targetRank);
                if (!sameColor(at(to), side)) addMove(from, to);
            }
            continue;
        }

        if (piece.type == PieceType::Bishop || piece.type == PieceType::Rook || piece.type == PieceType::Queen) {
            constexpr int bishopDirections[][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};
            constexpr int rookDirections[][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            const bool diagonal = piece.type == PieceType::Bishop || piece.type == PieceType::Queen;
            const bool straight = piece.type == PieceType::Rook || piece.type == PieceType::Queen;
            const auto addRay = [&](const int (&directions)[4][2]) {
                for (const auto& direction : directions) {
                    int targetFile = file + direction[0];
                    int targetRank = rank + direction[1];
                    while (inside(targetFile, targetRank)) {
                        const int to = square(targetFile, targetRank);
                        const Piece target = at(to);
                        if (sameColor(target, side)) break;
                        addMove(from, to);
                        if (!target.empty()) break;
                        targetFile += direction[0];
                        targetRank += direction[1];
                    }
                }
            };
            if (diagonal) addRay(bishopDirections);
            if (straight) addRay(rookDirections);
            continue;
        }

        if (piece.type == PieceType::King) {
            for (int fileOffset = -1; fileOffset <= 1; ++fileOffset) {
                for (int rankOffset = -1; rankOffset <= 1; ++rankOffset) {
                    if (fileOffset == 0 && rankOffset == 0) continue;
                    const int targetFile = file + fileOffset;
                    const int targetRank = rank + rankOffset;
                    if (!inside(targetFile, targetRank)) continue;
                    const int to = square(targetFile, targetRank);
                    if (!sameColor(at(to), side)) addMove(from, to);
                }
            }
            const int homeRank = side == Color::White ? 0 : 7;
            if (rank != homeRank) continue;
            for (const bool kingSide : {true, false}) {
                const unsigned char right = side == Color::White ? (kingSide ? WhiteKingSide : WhiteQueenSide) : (kingSide ? BlackKingSide : BlackQueenSide);
                if ((castling_ & right) == 0) continue;
                const int rookSquare = square(rookFile_[rightIndex(side, kingSide)], homeRank);
                const Piece rook = at(rookSquare);
                if (rook.type != PieceType::Rook || rook.color != side) continue;
                // The king must stand between the rook and the board edge on its side (always true for a valid right).
                if (kingSide ? file >= rookFile_[rightIndex(side, true)] : file <= rookFile_[rightIndex(side, false)]) continue;
                const int kingTarget = kingSide ? 6 : 2;
                const int rookTarget = kingSide ? 5 : 3;
                const int low = std::min({file, kingTarget, rookFile_[rightIndex(side, kingSide)], rookTarget});
                const int high = std::max({file, kingTarget, rookFile_[rightIndex(side, kingSide)], rookTarget});
                bool free = true;
                for (int check = low; check <= high && free; ++check) {
                    const int checkSquare = square(check, homeRank);
                    if (checkSquare != from && checkSquare != rookSquare && !at(checkSquare).empty()) free = false;
                }
                // The king may not start on, cross or land on an attacked square.
                for (int check = std::min(file, kingTarget); check <= std::max(file, kingTarget) && free; ++check) {
                    if (isSquareAttacked(square(check, homeRank), opposite(side))) free = false;
                }
                if (free) addMove(from, square(kingTarget, homeRank), PieceType::None, false, true, rookSquare);
            }
        }
    }
    return moves;
}

Board Board::after(const Move& move) const {
    Board copy = *this;
    copy.applyUnchecked(move);
    return copy;
}

std::vector<Move> Board::legalMoves() const {
    std::vector<Move> legal;
    for (const Move& move : pseudoLegalMoves(side_)) {
        const Board next = after(move);
        if (!next.inCheck(side_)) legal.push_back(move);
    }
    return legal;
}

std::vector<Move> Board::legalMovesFrom(int squareIndex) const {
    std::vector<Move> result;
    for (const Move& move : legalMoves()) {
        if (move.from == squareIndex) result.push_back(move);
    }
    return result;
}

std::optional<Move> Board::findLegalMove(int from, int to, PieceType promotion) const {
    const auto moves = legalMoves();
    // Ordinary moves first, so a king step onto the castling target square is not mistaken for castling.
    for (const Move& move : moves) {
        if (move.castle || !move.matches(from, to)) continue;
        if (move.promotion == PieceType::None || move.promotion == promotion) return move;
    }
    for (const Move& move : moves) {
        if (move.castle && move.from == from && (move.to == to || move.rookFrom == to)) return move;
    }
    return std::nullopt;
}

bool Board::isCapture(const Move& move) const {
    return move.enPassant || (!move.castle && !at(move.to).empty());
}

int Board::castleRookSquare(Color color, bool kingSide) const {
    if (color == Color::None) return -1;
    const unsigned char right = color == Color::White ? (kingSide ? WhiteKingSide : WhiteQueenSide) : (kingSide ? BlackKingSide : BlackQueenSide);
    if ((castling_ & right) == 0) return -1;
    return square(rookFile_[rightIndex(color, kingSide)], color == Color::White ? 0 : 7);
}

void Board::applyUnchecked(const Move& move) {
    Piece moving = squares_[static_cast<std::size_t>(move.from)];
    Piece captured = move.castle ? Piece{} : squares_[static_cast<std::size_t>(move.to)];
    const Color movingSide = moving.color;

    if (move.castle) {
        // King and rook are lifted first: in Chess960 they may swap places or land on each other's squares.
        const Piece rook = squares_[static_cast<std::size_t>(move.rookFrom)];
        const int rank = movingSide == Color::White ? 0 : 7;
        squares_[static_cast<std::size_t>(move.from)] = {};
        squares_[static_cast<std::size_t>(move.rookFrom)] = {};
        squares_[static_cast<std::size_t>(move.to)] = moving;
        squares_[static_cast<std::size_t>(square(fileOf(move.to) == 6 ? 5 : 3, rank))] = rook;
    } else {
        squares_[static_cast<std::size_t>(move.from)] = {};
        if (move.enPassant) {
            const int capturedSquare = move.to + (movingSide == Color::White ? -8 : 8);
            captured = squares_[static_cast<std::size_t>(capturedSquare)];
            squares_[static_cast<std::size_t>(capturedSquare)] = {};
        }
        if (move.promotion != PieceType::None) moving.type = move.promotion;
        squares_[static_cast<std::size_t>(move.to)] = moving;
    }

    // A castling right ends when its rook leaves or is captured on its home square, or when the king moves.
    const auto clearRookRight = [&](int location, Color owner) {
        const int homeRank = owner == Color::White ? 0 : 7;
        if (rankOf(location) != homeRank) return;
        for (const bool kingSide : {true, false}) {
            if (fileOf(location) == rookFile_[rightIndex(owner, kingSide)]) {
                const unsigned char right = owner == Color::White ? (kingSide ? WhiteKingSide : WhiteQueenSide) : (kingSide ? BlackKingSide : BlackQueenSide);
                castling_ &= static_cast<unsigned char>(~right);
            }
        }
    };
    if (moving.type == PieceType::King) {
        if (movingSide == Color::White) castling_ &= static_cast<unsigned char>(~(WhiteKingSide | WhiteQueenSide));
        else castling_ &= static_cast<unsigned char>(~(BlackKingSide | BlackQueenSide));
    }
    if (moving.type == PieceType::Rook) clearRookRight(move.from, movingSide);
    if (captured.type == PieceType::Rook) clearRookRight(move.to, captured.color);

    enPassant_ = -1;
    if (moving.type == PieceType::Pawn && std::abs(move.to - move.from) == 16) enPassant_ = (move.to + move.from) / 2;
    halfmove_ = (moving.type == PieceType::Pawn || !captured.empty() || move.enPassant) ? 0 : halfmove_ + 1;
    if (movingSide == Color::Black) ++fullmove_;
    side_ = opposite(side_);
}

bool Board::makeMove(const Move& move) {
    const auto legal = legalMoves();
    const auto found = std::find_if(legal.begin(), legal.end(), [&](const Move& candidate) {
        return candidate.from == move.from && candidate.to == move.to && candidate.promotion == move.promotion && candidate.castle == move.castle;
    });
    if (found == legal.end()) return false;
    applyUnchecked(*found);
    return true;
}

bool Board::insufficientMaterial() const {
    int minors = 0;
    int bishopsOnLight = 0;
    int bishopsOnDark = 0;
    for (int index = 0; index < 64; ++index) {
        const Piece piece = squares_[static_cast<std::size_t>(index)];
        if (piece.empty() || piece.type == PieceType::King) continue;
        if (piece.type == PieceType::Pawn || piece.type == PieceType::Rook || piece.type == PieceType::Queen) return false;
        ++minors;
        if (piece.type == PieceType::Bishop) {
            if (((fileOf(index) + rankOf(index)) & 1) == 0) ++bishopsOnDark;
            else ++bishopsOnLight;
        }
    }
    if (minors <= 1) return true;                                      // K v K, K+minor v K
    const int knights = minors - bishopsOnLight - bishopsOnDark;
    return knights == 0 && (bishopsOnLight == 0 || bishopsOnDark == 0);  // only bishops, all on one colour
}

GameState Board::gameState() const {
    const auto moves = legalMoves();
    if (moves.empty()) {
        if (inCheck(side_)) return side_ == Color::White ? GameState::BlackWon : GameState::WhiteWon;
        return GameState::DrawStalemate;
    }
    if (insufficientMaterial()) return GameState::DrawInsufficient;
    if (halfmove_ >= 100) return GameState::DrawFiftyMove;
    return GameState::Playing;
}

std::string Board::positionKey() const {
    std::string key = fen();
    // Drop the move counters.
    for (int spaces = 0; spaces < 2 && !key.empty();) {
        if (key.back() == ' ') ++spaces;
        key.pop_back();
    }
    // The en passant square only matters if a pawn can really capture there.
    if (enPassant_ >= 0) {
        bool capturable = false;
        for (const Move& move : legalMoves()) capturable = capturable || move.enPassant;
        if (!capturable) {
            const std::size_t last = key.rfind(' ');
            key = key.substr(0, last) + " -";
        }
    }
    return key;
}

std::string Board::fen() const {
    std::ostringstream stream;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const Piece piece = at(square(file, rank));
            if (piece.empty()) {
                ++empty;
            } else {
                if (empty != 0) stream << empty;
                empty = 0;
                stream << pieceToFen(piece);
            }
        }
        if (empty != 0) stream << empty;
        if (rank != 0) stream << '/';
    }
    stream << (side_ == Color::White ? " w " : " b ");
    if (castling_ == 0) {
        stream << '-';
    } else if (chess960_) {
        // Shredder-FEN: the file letter of the rook (upper case for White), outermost rook first.
        const auto letter = [&](bool white, bool kingSide) {
            return static_cast<char>((white ? 'A' : 'a') + rookFile_[rightIndex(white ? Color::White : Color::Black, kingSide)]);
        };
        if (castling_ & WhiteKingSide) stream << letter(true, true);
        if (castling_ & WhiteQueenSide) stream << letter(true, false);
        if (castling_ & BlackKingSide) stream << letter(false, true);
        if (castling_ & BlackQueenSide) stream << letter(false, false);
    } else {
        if (castling_ & WhiteKingSide) stream << 'K';
        if (castling_ & WhiteQueenSide) stream << 'Q';
        if (castling_ & BlackKingSide) stream << 'k';
        if (castling_ & BlackQueenSide) stream << 'q';
    }
    stream << ' ' << (enPassant_ < 0 ? "-" : algebraic(enPassant_));
    stream << ' ' << halfmove_ << ' ' << fullmove_;
    return stream.str();
}

bool Board::loadFen(const std::string& fenText) {
    std::istringstream stream(fenText);
    std::string placement;
    std::string active;
    std::string castle;
    std::string ep;
    int halfmove = 0;
    int fullmove = 1;
    if (!(stream >> placement >> active >> castle >> ep)) return false;
    if (!(stream >> halfmove)) halfmove = 0;
    if (!(stream >> fullmove)) fullmove = 1;

    std::array<Piece, 64> parsed{};
    int rank = 7;
    int file = 0;
    for (const char value : placement) {
        if (value == '/') {
            if (file != 8 || rank == 0) return false;
            --rank;
            file = 0;
        } else if (value >= '1' && value <= '8') {
            file += value - '0';
            if (file > 8) return false;
        } else {
            const Piece piece = pieceFromFen(value);
            if (piece.empty() || file >= 8) return false;
            parsed[static_cast<std::size_t>(square(file++, rank))] = piece;
        }
    }
    if (rank != 0 || file != 8 || (active != "w" && active != "b")) return false;

    // Exactly one king per side; no pawns on the first or last rank.
    int whiteKings = 0;
    int blackKings = 0;
    std::array<int, 2> kingFile{{-1, -1}};
    for (int index = 0; index < 64; ++index) {
        const Piece piece = parsed[static_cast<std::size_t>(index)];
        if (piece.type == PieceType::King) {
            if (piece.color == Color::White) { ++whiteKings; kingFile[0] = index; }
            else { ++blackKings; kingFile[1] = index; }
        }
        if (piece.type == PieceType::Pawn && (rankOf(index) == 0 || rankOf(index) == 7)) return false;
    }
    if (whiteKings != 1 || blackKings != 1) return false;

    // Castling: KQkq (outermost rook) or Shredder/X-FEN file letters.
    unsigned char rights = 0;
    std::array<int, 4> files{{7, 0, 7, 0}};
    bool nonStandard = false;
    if (castle != "-") {
        for (const char value : castle) {
            const bool white = std::isupper(static_cast<unsigned char>(value)) != 0;
            const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(value)));
            const Color color = white ? Color::White : Color::Black;
            const int homeRank = white ? 0 : 7;
            const int kingSquare = kingFile[white ? 0 : 1];
            if (lower != 'k' && lower != 'q' && (lower < 'a' || lower > 'h')) return false;
            if (rankOf(kingSquare) != homeRank) return false;
            const int kingFileIndex = fileOf(kingSquare);
            bool kingSide = lower == 'k';
            int rookFileIndex = -1;
            if (lower == 'k' || lower == 'q') {
                // Outermost rook on that side of the king.
                for (int f = kingSide ? 7 : 0; kingSide ? f > kingFileIndex : f < kingFileIndex; f += kingSide ? -1 : 1) {
                    const Piece candidate = parsed[static_cast<std::size_t>(square(f, homeRank))];
                    if (candidate.type == PieceType::Rook && candidate.color == color) { rookFileIndex = f; break; }
                }
            } else {
                rookFileIndex = lower - 'a';
                kingSide = rookFileIndex > kingFileIndex;
                nonStandard = true;
            }
            if (rookFileIndex < 0 || rookFileIndex == kingFileIndex) return false;
            const Piece rook = parsed[static_cast<std::size_t>(square(rookFileIndex, homeRank))];
            if (rook.type != PieceType::Rook || rook.color != color) return false;
            const unsigned char right = white ? (kingSide ? WhiteKingSide : WhiteQueenSide) : (kingSide ? BlackKingSide : BlackQueenSide);
            rights |= right;
            files[rightIndex(color, kingSide)] = rookFileIndex;
            if (kingFileIndex != 4 || rookFileIndex != (kingSide ? 7 : 0)) nonStandard = true;
        }
    }
    const int parsedEp = ep == "-" ? -1 : fromAlgebraic(ep);
    if (ep != "-" && parsedEp < 0) return false;

    squares_ = parsed;
    side_ = active == "w" ? Color::White : Color::Black;
    castling_ = rights;
    rookFile_ = files;
    enPassant_ = parsedEp;
    halfmove_ = std::max(0, halfmove);
    fullmove_ = std::max(1, fullmove);
    chess960_ = chess960_ || nonStandard;
    return true;
}

std::string Board::chess960BackRank(int index) {
    index = ((index % 960) + 960) % 960;
    std::array<char, 8> rank{};
    rank.fill(' ');
    const auto place = [&](int nth, char piece) {  // nth free square, counted from the a-file
        for (int file = 0; file < 8; ++file) {
            if (rank[static_cast<std::size_t>(file)] != ' ') continue;
            if (nth-- == 0) { rank[static_cast<std::size_t>(file)] = piece; return; }
        }
    };
    rank[static_cast<std::size_t>(1 + 2 * (index % 4))] = 'B';  // light-squared bishop: b d f h
    index /= 4;
    rank[static_cast<std::size_t>(2 * (index % 4))] = 'B';      // dark-squared bishop: a c e g
    index /= 4;
    place(index % 6, 'Q');
    index /= 6;
    constexpr int knights[10][2] = {{0, 1}, {0, 2}, {0, 3}, {0, 4}, {1, 2}, {1, 3}, {1, 4}, {2, 3}, {2, 4}, {3, 4}};
    // Place the second knight first so the first index stays valid.
    place(knights[index][1], 'N');
    place(knights[index][0], 'N');
    place(0, 'R');
    place(0, 'K');
    place(0, 'R');
    return std::string(rank.begin(), rank.end());
}

void Board::setupChess960(int index) {
    const std::string back = chess960BackRank(index);
    squares_.fill({});
    int kingFile = 4;
    std::array<int, 2> rooks{{0, 7}};
    int rookCount = 0;
    for (int file = 0; file < 8; ++file) {
        const Piece piece = pieceFromFen(back[static_cast<std::size_t>(file)]);
        squares_[static_cast<std::size_t>(square(file, 0))] = {piece.type, Color::White};
        squares_[static_cast<std::size_t>(square(file, 7))] = {piece.type, Color::Black};
        squares_[static_cast<std::size_t>(square(file, 1))] = {PieceType::Pawn, Color::White};
        squares_[static_cast<std::size_t>(square(file, 6))] = {PieceType::Pawn, Color::Black};
        if (piece.type == PieceType::King) kingFile = file;
        if (piece.type == PieceType::Rook && rookCount < 2) rooks[static_cast<std::size_t>(rookCount++)] = file;
    }
    (void)kingFile;
    side_ = Color::White;
    castling_ = WhiteKingSide | WhiteQueenSide | BlackKingSide | BlackQueenSide;
    rookFile_ = {rooks[1], rooks[0], rooks[1], rooks[0]};
    chess960_ = true;
    enPassant_ = -1;
    halfmove_ = 0;
    fullmove_ = 1;
}

// ---------------------------------------------------------------------------------------------
// Notation
// ---------------------------------------------------------------------------------------------

std::string Board::uci(const Move& move) const {
    std::string text = algebraic(move.from);
    text += algebraic(move.castle && chess960_ ? move.rookFrom : move.to);
    switch (move.promotion) {
        case PieceType::Queen: text += 'q'; break;
        case PieceType::Rook: text += 'r'; break;
        case PieceType::Bishop: text += 'b'; break;
        case PieceType::Knight: text += 'n'; break;
        default: break;
    }
    return text;
}

std::optional<Move> Board::parseUci(const std::string& text) const {
    if (text.size() < 4) return std::nullopt;
    const int from = fromAlgebraic(text.substr(0, 2));
    const int to = fromAlgebraic(text.substr(2, 2));
    if (from < 0 || to < 0) return std::nullopt;
    PieceType promotion = PieceType::None;
    if (text.size() >= 5) {
        switch (text[4]) {
            case 'q': promotion = PieceType::Queen; break;
            case 'r': promotion = PieceType::Rook; break;
            case 'b': promotion = PieceType::Bishop; break;
            case 'n': promotion = PieceType::Knight; break;
            default: return std::nullopt;
        }
    }
    for (const Move& move : legalMoves()) {
        if (move.from != from || move.promotion != promotion) continue;
        if (move.castle) {
            if (move.rookFrom == to || (!chess960_ && move.to == to)) return move;
        } else if (move.to == to) {
            return move;
        }
    }
    return std::nullopt;
}

std::string Board::san(const Move& move) const {
    const Piece piece = at(move.from);
    std::string text;
    if (move.castle) {
        text = fileOf(move.to) == 6 ? "O-O" : "O-O-O";
    } else if (piece.type == PieceType::Pawn) {
        if (isCapture(move)) {
            text += static_cast<char>('a' + fileOf(move.from));
            text += 'x';
        }
        text += algebraic(move.to);
        if (move.promotion != PieceType::None) {
            text += '=';
            text += static_cast<char>(std::toupper(pieceToFen({move.promotion, Color::White})));
        }
    } else {
        text += static_cast<char>(std::toupper(pieceToFen({piece.type, Color::White})));
        // Disambiguate against other pieces of the same kind that can reach the same square.
        bool sameFile = false;
        bool sameRank = false;
        bool ambiguous = false;
        for (const Move& other : legalMoves()) {
            if (other.from == move.from || other.to != move.to || other.castle) continue;
            const Piece otherPiece = at(other.from);
            if (otherPiece.type != piece.type || otherPiece.color != piece.color) continue;
            ambiguous = true;
            if (fileOf(other.from) == fileOf(move.from)) sameFile = true;
            if (rankOf(other.from) == rankOf(move.from)) sameRank = true;
        }
        if (ambiguous) {
            if (!sameFile) text += static_cast<char>('a' + fileOf(move.from));
            else if (!sameRank) text += static_cast<char>('1' + rankOf(move.from));
            else text += algebraic(move.from);
        }
        if (isCapture(move)) text += 'x';
        text += algebraic(move.to);
    }
    const Board next = after(move);
    if (next.inCheck(next.side_)) text += next.legalMoves().empty() ? '#' : '+';
    return text;
}

std::optional<Move> Board::parseSan(const std::string& text) const {
    const auto strip = [](std::string value) {
        std::string result;
        for (const char c : value) {
            if (c == '+' || c == '#' || c == '!' || c == '?' || c == ' ') continue;
            result += c == '0' ? 'O' : c;  // "0-0" is accepted as castling
        }
        return result;
    };
    const std::string wanted = strip(text);
    if (wanted.empty()) return std::nullopt;
    for (const Move& move : legalMoves()) {
        if (strip(san(move)) == wanted) return move;
    }
    return std::nullopt;
}

}  // namespace chessforge
