# Changelog

## 0.3.0

- **Chess960 (Fischer random)**: all 960 start positions (pick a number or random in the menu), correct castling (select the king and click your rook), Shredder FEN, UCI_Chess960 for Stockfish.
- **Game analysis**: finished games are archived (`saves/games`, with PGN); the Analysis screen rates every move (best / good / inaccuracy / mistake / blunder), shows accuracy per side, an evaluation bar and graph, the engine's better move, and jumps between mistakes. Analysis speed is set in Settings.
- **Lessons**: 13 interactive lessons - 6 gambits (Evans, Queen's, Danish, Smith-Morra, King's, Budapest) and 7 traps (Fool's mate, Scholar's mate, Legal, Blackburne, Elephant, Noah's Ark, Fried Liver) with hints and commentary (English and Russian).
- Lessons in Ukrainian, German, Spanish, French, Italian and Portuguese (previously English and Russian only); a test checks that every lesson text is translated and drawable.
- **Lesson demo**: in the lesson list press Left/Right to switch PRACTICE / DEMO; in the demo the program plays both sides with commentary, A pauses, Left/Right step back and forward, Start restarts.
- **New main menu** (Continue, New game, Chess960, Analysis, Lessons, Settings, Help, Exit); the Menu button returns to it from anywhere.
- Fixes: Stockfish is started once instead of once per move; different ELO below 1320 now really play differently; the computer thinks in the background (the screen no longer freezes); promotion piece can be chosen; draws by insufficient material and threefold repetition; checkmate on the 100th half-move is no longer scored as a draw; positions without kings are rejected; "New game" asks for confirmation; autosave keeps the whole game, so undo works after restart; last move is highlighted.

## 0.2.2

- Settings, Controls and Help screens no longer show pieces of the sidebar behind the panel.
- Release packaging: `ChessForge3D-manual.zip` (unzip into the SD card root, recommended), `ChessForge3D.muxapp` (experimental), `SHA256SUMS.txt`, release notes taken from this file.
- Licence notices are shipped with the game (`licenses/`): Stockfish (GPLv3) and the Lichess `cburnett` piece set (GPLv2+, Colin M.L. Burnett).
- README: installation by unzipping, correct `saves/` path, credits and licences.

## 0.2.1

- Four Lichess board themes (Brown, Blue, Green, Purple) with Lichess-style dark interface colours.

## 0.2.0

- 8 interface languages (EN, RU, UK, DE, ES, FR, IT, PT), chosen in Settings; Cyrillic added to the built-in font.
- In-game button remapping (Settings -> Controls), stored in `saves/controls.cfg`; on-screen hints show the real buttons.
- Two-player mode on one device with optional automatic board turn and a remembered cursor per player.
- Cursor, selection and move markers are coloured against the real colour of the square (contrast >= 3:1 on every theme and custom palette) and get a thin black/white halo.
- New 3D piece models (lathe-turned bodies, crenellated rook, horse-head knight) rendered as shaded sprites with outline and contact shadow; the selected piece is lifted.
- Board coordinates follow the board orientation in 2D and are shown in 3D.
- "Check" indicator in the sidebar; long texts are shrunk to fit instead of running off the panel.
- New tests: `ui_tests` (translations and font coverage, button mapping, 3D pieces).
