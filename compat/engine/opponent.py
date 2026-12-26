# SPDX-License-Identifier: GPL-3.0-or-later
"""Line-oriented opponent for the 1988 /usr/games/chess interface."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import chess

board = chess.Board()
values = [0, 100, 320, 330, 500, 900, 0]


def evaluate(move):
    score = values[board.piece_type_at(move.to_square) or 0]
    if move.promotion:
        score += values[move.promotion]
    board.push(move)
    if board.is_checkmate():
        score += 100000
    elif board.is_check():
        score += 20
    score -= max((values[board.piece_type_at(m.to_square) or 0]
                  for m in board.generate_legal_captures()), default=0)
    score -= chess.square_distance(move.to_square, chess.E4)
    board.pop()
    return score


def reply():
    move = max(list(board.legal_moves), key=evaluate, default=None)
    if move is None:
        print("Game over", board.result())
    else:
        print(move.uci())
        board.push(move)


for request in sys.stdin:
    text = request.strip()
    if text == "algebraic":
        print("Chess")
    elif text == "first":
        reply()
    elif text == "Z":
        print("eh?")
    elif not text:
        for rank in reversed(range(8)):
            row = [board.piece_at(chess.square(file, rank)) for file in range(8)]
            print(str(rank + 1) + "  " + " ".join(p.symbol().swapcase() if p else "." for p in row))
    else:
        try:
            move = board.parse_uci(text)
        except ValueError:
            try:
                move = board.parse_uci(text + "q")
            except ValueError:
                print("Illegal move")
                continue
        if not move or board.is_game_over():
            print("Illegal move")
            continue
        print(str(board.fullmove_number) + ". " + move.uci())
        board.push(move)
        reply()
