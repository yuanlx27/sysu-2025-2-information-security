#!/usr/bin/env python3
"""Recover a Vigenere key using IC and English-frequency analysis."""

from __future__ import annotations

import argparse
from collections import Counter
from pathlib import Path


# Relative frequencies of A--Z in ordinary English text.
ENGLISH_FREQUENCIES = (
    0.0820, 0.0150, 0.0280, 0.0430, 0.1270, 0.0220, 0.0200,
    0.0610, 0.0700, 0.0015, 0.0077, 0.0400, 0.0240, 0.0670,
    0.0750, 0.0190, 0.00095, 0.0600, 0.0630, 0.0910, 0.0280,
    0.0098, 0.0240, 0.0015, 0.0200, 0.00074,
)


def normalize(text: str) -> str:
    """Keep ASCII letters only and convert them to uppercase."""
    return "".join(character for character in text.upper() if "A" <= character <= "Z")


def index_of_coincidence(text: str) -> float:
    """Return sum(f_i(f_i - 1)) / (N(N - 1))."""
    length = len(text)
    if length < 2:
        return 0.0
    counts = Counter(text)
    return sum(count * (count - 1) for count in counts.values()) / (
        length * (length - 1)
    )


def average_column_ic(text: str, key_length: int) -> float:
    """Split text into key_length columns and average their IC values."""
    columns = (text[offset::key_length] for offset in range(key_length))
    return sum(index_of_coincidence(column) for column in columns) / key_length


def guess_key_length(text: str, maximum: int, threshold: float = 0.06) -> tuple[int, list[float]]:
    """Choose the first period whose column IC is close to English.

    Multiples of the real period also have a high IC, so selecting the first
    period above the threshold favors the fundamental period.
    """
    scores = [average_column_ic(text, length) for length in range(1, maximum + 1)]
    for length, score in enumerate(scores, start=1):
        if score >= threshold:
            return length, scores
    return max(range(1, maximum + 1), key=lambda length: scores[length - 1]), scores


def chi_squared_for_shift(column: str, shift: int) -> float:
    """Score one Caesar decryption shift against expected English frequencies."""
    length = len(column)
    cipher_counts = Counter(ord(character) - ord("A") for character in column)
    score = 0.0
    for plain_value, frequency in enumerate(ENGLISH_FREQUENCIES):
        observed = cipher_counts.get((plain_value + shift) % 26, 0)
        expected = length * frequency
        score += (observed - expected) ** 2 / expected
    return score


def recover_key(text: str, key_length: int) -> tuple[str, list[float]]:
    """Recover each Vigenere key letter as an independent Caesar shift."""
    shifts: list[int] = []
    scores: list[float] = []
    for offset in range(key_length):
        column = text[offset::key_length]
        score, shift = min(
            (chi_squared_for_shift(column, shift), shift) for shift in range(26)
        )
        shifts.append(shift)
        scores.append(score)
    key = "".join(chr(ord("A") + shift) for shift in shifts)
    return key, scores


def decrypt(text: str, key: str) -> str:
    """Decrypt normalized Vigenere ciphertext with A=0, ..., Z=25."""
    shifts = [ord(character) - ord("A") for character in key]
    return "".join(
        chr((ord(character) - ord("A") - shifts[index % len(shifts)]) % 26 + ord("A"))
        for index, character in enumerate(text)
    )


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ciphertext", type=Path, help="path to the ciphertext file")
    parser.add_argument(
        "--max-key-length",
        type=int,
        default=20,
        help="largest candidate key length to test (default: 20)",
    )
    parser.add_argument(
        "--key-length",
        type=int,
        help="use a known key length instead of automatic selection",
    )
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    ciphertext = normalize(args.ciphertext.read_text(encoding="utf-8"))
    if not ciphertext:
        raise SystemExit("ciphertext contains no ASCII letters")
    if args.max_key_length < 1:
        raise SystemExit("--max-key-length must be positive")

    guessed_length, ic_scores = guess_key_length(ciphertext, args.max_key_length)
    key_length = args.key_length or guessed_length
    if key_length < 1:
        raise SystemExit("--key-length must be positive")
    key, chi_scores = recover_key(ciphertext, key_length)
    plaintext = decrypt(ciphertext, key)

    print(f"Ciphertext length: {len(ciphertext)}")
    print(f"Overall IC: {index_of_coincidence(ciphertext):.6f}")
    print("Average column IC:")
    for length, score in enumerate(ic_scores, start=1):
        print(f"  {length:2d}: {score:.6f}")
    print(f"Selected key length: {key_length}")
    print("Column shifts:")
    for index, (letter, score) in enumerate(zip(key, chi_scores), start=1):
        print(f"  column {index}: {ord(letter) - ord('A'):2d} ({letter}), chi^2={score:.3f}")
    print(f"Recovered key: {key}")
    print("Plaintext:")
    print(plaintext)


if __name__ == "__main__":
    main()
