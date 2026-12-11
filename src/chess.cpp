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
    enPassant_ = -1;
    halfmove_ = 0;
    fullmove_ = 1;
    chess960_ = false;
    kingFile_ = 4;
    rookFileK_ = 7;
    rookFileQ_ = 0;
}

void Board::resetChess960(int index) {
    index = ((index % 960) + 960) % 960;
    std::array<PieceType, 8> back{};
    back.fill(PieceType::None);
    int n = index;
    back[static_cast<std::size_t>(1 + 2 * (n % 4))] = PieceType::Bishop;
    n /= 4;
    back[static_cast<std::size_t>(2 * (n % 4))] = PieceType::Bishop;
    n /= 4;
    const auto placeFree = [&](int nth, PieceType type) {
        for (std::size_t file = 0; file < 8; ++file) {
            if (back[file] != PieceType::None) continue;
            if (nth-- == 0) { back[file] = type; return; }
        }
    };
    placeFree(n % 6, PieceType::Queen);
    n /= 6;
    constexpr int knightPairs[10][2] = {{0, 1}, {0, 2}, {0, 3}, {0, 4}, {1, 2}, {1, 3}, {1, 4}, {2, 3}, {2, 4}, {3, 4}};
    const int first = knightPairs[n][0];
    const int second = knightPairs[n][1];
    placeFree(second, PieceType::Knight);  // place the later one first so indexes stay valid
    placeFree(first, PieceType::Knight);
    placeFree(0, PieceType::Rook);
    placeFree(0, PieceType::King);
    placeFree(0, PieceType::Rook);

    squares_.fill({});
    for (int file = 0; file < 8; ++file) {
        const PieceType type = back[static_cast<std::size_t>(file)];
        squares_[static_cast<std::size_t>(square(file, 0))] = {type, Color::White};
        squares_[static_cast<std::size_t>(square(file, 1))] = {PieceType::Pawn, Color::White};
        squares_[static_cast<std::size_t>(square(file, 6))] = {PieceType::Pawn, Color::Black};
        squares_[static_cast<std::size_t>(square(file, 7))] = {type, Color::Black};
        if (type == PieceType::King) kingFile_ = file;
    }
    int rooks = 0;
    for (int file = 0; file < 8; ++file) {
        if (back[static_cast<std::size_t>(file)] != PieceType::Rook) continue;
        if (rooks++ == 0) rookFileQ_ = file; else rookFileK_ = file;
    }
    side_ = Color::White;
    castling_ = WhiteKingSide | WhiteQueenSide | BlackKingSide | BlackQueenSide;
    enPassant_ = -1;
    halfmove_ = 0;
    fullmove_ = 1;
    chess960_ = kingFile_ != 4 || rookFileK_ != 7 || rookFileQ_ != 0;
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
            if (rank == homeRank && file == kingFile_) {
                const auto tryCastle = [&](bool kingSide) {
                    const unsigned char right = kingSide ? (side == Color::White ? WhiteKingSide : BlackKingSide)
                                                         : (side == Color::White ? WhiteQueenSide : BlackQueenSide);
                    if ((castling_ & right) == 0) return;
                    const int rookFile = kingSide ? rookFileK_ : rookFileQ_;
                    const int kingTarget = kingSide ? 6 : 2;
                    const int rookTarget = kingSide ? 5 : 3;
                    const int rookSquare = square(rookFile, homeRank);
                    const Piece rook = at(rookSquare);
                    if (rook.type != PieceType::Rook || rook.color != side) return;
                    const int low = std::min(std::min(file, rookFile), std::min(kingTarget, rookTarget));
                    const int high = std::max(std::max(file, rookFile), std::max(kingTarget, rookTarget));
                    for (int f = low; f <= high; ++f) {
                        const int sq = square(f, homeRank);
                        if (sq != from && sq != rookSquare && !at(sq).empty()) return;
                    }
                    Board withoutKing = *this;
                    withoutKing.squares_[static_cast<std::size_t>(from)] = {};
                    for (int f = std::min(file, kingTarget); f <= std::max(file, kingTarget); ++f) {
                        if (withoutKing.isSquareAttacked(square(f, homeRank), opposite(side))) return;
                    }
                    addMove(from, square(kingTarget, homeRank), PieceType::None, false, true, rookSquare);
                };
                tryCastle(true);
                tryCastle(false);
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
    for (const Move& move : legalMoves()) {
        if (move.from != from) continue;
        if (move.castle) {
            // Castling is entered as "king to its destination" (2+ files away) or, in Chess960, "king takes own rook".
            const bool byRook = chess960_ && move.rookFrom == to;
            const bool byTarget = move.to == to && std::abs(fileOf(move.to) - fileOf(move.from)) >= 2;
            if (byRook || byTarget) return move;
            continue;
        }
        if (move.to != to) continue;
        if (move.promotion == PieceType::None || move.promotion == promotion) return move;
    }
    return std::nullopt;
}

void Board::applyUnchecked(const Move& move) {
    Piece moving = squares_[static_cast<std::size_t>(move.from)];
    const Piece castleRook = move.castle ? squares_[static_cast<std::size_t>(move.rookFrom)] : Piece{};
    Piece captured = move.castle ? Piece{} : squares_[static_cast<std::size_t>(move.to)];
    const Color movingSide = moving.color;

    squares_[static_cast<std::size_t>(move.from)] = {};
    if (move.castle) squares_[static_cast<std::size_t>(move.rookFrom)] = {};
    if (move.enPassant) {
        const int capturedSquare = move.to + (movingSide == Color::White ? -8 : 8);
        captured = squares_[static_cast<std::size_t>(capturedSquare)];
        squares_[static_cast<std::size_t>(capturedSquare)] = {};
    }
    if (move.promotion != PieceType::None) moving.type = move.promotion;
    squares_[static_cast<std::size_t>(move.to)] = moving;

    if (move.castle) {
        const int rank = movingSide == Color::White ? 0 : 7;
        squares_[static_cast<std::size_t>(square(fileOf(move.to) == 6 ? 5 : 3, rank))] = castleRook;
    }

    const auto clearRookRight = [&](int location) {
        if (location == square(rookFileQ_, 0)) castling_ &= static_cast<unsigned char>(~WhiteQueenSide);
        if (location == square(rookFileK_, 0)) castling_ &= static_cast<unsigned char>(~WhiteKingSide);
        if (location == square(rookFileQ_, 7)) castling_ &= static_cast<unsigned char>(~BlackQueenSide);
        if (location == square(rookFileK_, 7)) castling_ &= static_cast<unsigned char>(~BlackKingSide);
    };
    if (moving.type == PieceType::King) {
        if (movingSide == Color::White) castling_ &= static_cast<unsigned char>(~(WhiteKingSide | WhiteQueenSide));
        else castling_ &= static_cast<unsigned char>(~(BlackKingSide | BlackQueenSide));
    }
    if (moving.type == PieceType::Rook) clearRookRight(move.from);
    if (captured.type == PieceType::Rook) clearRookRight(move.to);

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
    for (const Piece piece : squares_) {
        if (piece.empty() || piece.type == PieceType::King) continue;
        if (piece.type == PieceType::Knight || piece.type == PieceType::Bishop) ++minors;
        else return false;
    }
    return minors <= 1;
}

std::string Board::positionKey() const {
    const std::string text = fen();
    std::size_t end = 0;
    for (int spaces = 0; end < text.size(); ++end) {
        if (text[end] == ' ' && ++spaces == 4) break;
    }
    return text.substr(0, end);
}

GameState Board::gameState() const {
    if (halfmove_ >= 100) return GameState::DrawFiftyMove;
    if (insufficientMaterial()) return GameState::DrawMaterial;
    const auto moves = legalMoves();
    if (!moves.empty()) return GameState::Playing;
    if (inCheck(side_)) return side_ == Color::White ? GameState::BlackWon : GameState::WhiteWon;
    return GameState::DrawStalemate;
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
    if (castling_ == 0) stream << '-';
    else if (chess960_) {
        if (castling_ & WhiteKingSide) stream << static_cast<char>('A' + rookFileK_);
        if (castling_ & WhiteQueenSide) stream << static_cast<char>('A' + rookFileQ_);
        if (castling_ & BlackKingSide) stream << static_cast<char>('a' + rookFileK_);
        if (castling_ & BlackQueenSide) stream << static_cast<char>('a' + rookFileQ_);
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
    if (!(stream >> placement >> active >> castle >> ep >> halfmove >> fullmove)) return false;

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

    unsigned char rights = 0;
    int parsedKingFile = -1;
    int parsedRookK = -1;
    int parsedRookQ = -1;
    if (castle != "-") {
        for (const char value : castle) {
            const bool white = std::isupper(static_cast<unsigned char>(value)) != 0;
            const Color owner = white ? Color::White : Color::Black;
            const int home = white ? 0 : 7;
            int kingAt = -1;
            for (int f = 0; f < 8; ++f) {
                const Piece p = parsed[static_cast<std::size_t>(square(f, home))];
                if (p.type == PieceType::King && p.color == owner) kingAt = f;
            }
            if (kingAt < 0) return false;
            const auto isRook = [&](int f) {
                const Piece p = parsed[static_cast<std::size_t>(square(f, home))];
                return p.type == PieceType::Rook && p.color == owner;
            };
            const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(value)));
            int rookFile = -1;
            if (lower == 'k') {
                for (int f = 7; f > kingAt; --f) if (isRook(f)) { rookFile = f; break; }
            } else if (lower == 'q') {
                for (int f = 0; f < kingAt; ++f) if (isRook(f)) { rookFile = f; break; }
            } else if (lower >= 'a' && lower <= 'h') {
                rookFile = lower - 'a';
                if (!isRook(rookFile)) return false;
            } else {
                return false;
            }
            if (rookFile < 0 || rookFile == kingAt) return false;
            const bool kingSide = rookFile > kingAt;
            rights |= white ? (kingSide ? WhiteKingSide : WhiteQueenSide) : (kingSide ? BlackKingSide : BlackQueenSide);
            parsedKingFile = kingAt;
            if (kingSide) parsedRookK = rookFile; else parsedRookQ = rookFile;
        }
    }
    const int parsedEp = ep == "-" ? -1 : fromAlgebraic(ep);
    if (ep != "-" && parsedEp < 0) return false;

    squares_ = parsed;
    kingFile_ = parsedKingFile >= 0 ? parsedKingFile : 4;
    rookFileK_ = parsedRookK >= 0 ? parsedRookK : 7;
    rookFileQ_ = parsedRookQ >= 0 ? parsedRookQ : 0;
    chess960_ = kingFile_ != 4 || rookFileK_ != 7 || rookFileQ_ != 0;
    side_ = active == "w" ? Color::White : Color::Black;
    castling_ = rights;
    enPassant_ = parsedEp;
    halfmove_ = std::max(0, halfmove);
    fullmove_ = std::max(1, fullmove);
    return true;
}

std::string Board::san(const Move& move) const {
    const Piece piece = at(move.from);
    std::string out;
    if (move.castle) {
        out = fileOf(move.to) == 6 ? "O-O" : "O-O-O";
    } else {
        const bool capture = !at(move.to).empty() || move.enPassant;
        if (piece.type == PieceType::Pawn) {
            if (capture) { out += static_cast<char>('a' + fileOf(move.from)); }
        } else {
            switch (piece.type) {
                case PieceType::Knight: out += 'N'; break;
                case PieceType::Bishop: out += 'B'; break;
                case PieceType::Rook: out += 'R'; break;
                case PieceType::Queen: out += 'Q'; break;
                default: out += 'K'; break;
            }
            bool any = false;
            bool shareFile = false;
            bool shareRank = false;
            for (const Move& other : legalMoves()) {
                if (other.castle || other.from == move.from || other.to != move.to) continue;
                if (at(other.from).type != piece.type) continue;
                any = true;
                if (fileOf(other.from) == fileOf(move.from)) shareFile = true;
                if (rankOf(other.from) == rankOf(move.from)) shareRank = true;
            }
            if (any) {
                if (!shareFile) out += static_cast<char>('a' + fileOf(move.from));
                else if (!shareRank) out += static_cast<char>('1' + rankOf(move.from));
                else out += algebraic(move.from);
            }
        }
        if (capture) out += 'x';
        out += algebraic(move.to);
        if (move.promotion != PieceType::None) {
            out += '=';
            out += pieceToFen({move.promotion, Color::White});
        }
    }
    const Board next = after(move);
    if (next.inCheck(next.side_)) out += next.legalMoves().empty() ? '#' : '+';
    return out;
}

std::string Board::uci(const Move& move) const {
    std::string out = algebraic(move.from) + algebraic(move.castle && chess960_ ? move.rookFrom : move.to);
    if (move.promotion != PieceType::None) out += static_cast<char>(std::tolower(static_cast<unsigned char>(pieceToFen({move.promotion, Color::White}))));
    return out;
}

std::optional<Move> Board::moveFromUci(const std::string& text) const {
    if (text.size() < 4) return std::nullopt;
    const int from = fromAlgebraic(text.substr(0, 2));
    const int to = fromAlgebraic(text.substr(2, 2));
    if (from < 0 || to < 0) return std::nullopt;
    PieceType promotion = PieceType::Queen;
    if (text.size() >= 5) {
        const Piece p = pieceFromFen(static_cast<char>(std::toupper(static_cast<unsigned char>(text[4]))));
        if (!p.empty()) promotion = p.type;
    }
    return findLegalMove(from, to, promotion);
}

std::optional<Move> Board::moveFromSan(const std::string& text) const {
    const auto clean = [](std::string value) {
        std::string result;
        for (const char c : value) {
            if (c == '+' || c == '#' || c == '!' || c == '?') continue;
            result += c == '0' ? 'O' : c;
        }
        return result;
    };
    const std::string wanted = clean(text);
    for (const Move& move : legalMoves()) {
        if (clean(san(move)) == wanted) return move;
    }
    return std::nullopt;
}

}  // namespace chessforge



