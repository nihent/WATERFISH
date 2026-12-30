"""Exact reference implementation and binary serializer for WATERFISH WFNN v1.

Architecture: 768 -> 256 (dual perspective) -> SCReLU -> 1
Quantization: QA=255, QB=64, SCALE=400
"""

from __future__ import annotations

import struct
from dataclasses import dataclass
from typing import List, Tuple

import numpy as np

WFNN_MAGIC = 0x4E4E4657  # "WFNN" little-endian
WFNN_VERSION = 1
INPUT_SIZE = 768
HIDDEN_SIZE = 256
QA = 255
QB = 64
SCALE = 400
FLAG_TRAINED = 1

HEADER_FMT = "<IIIIIIIIQ64s"
HEADER_SIZE = struct.calcsize(HEADER_FMT)
assert HEADER_SIZE == 104

PAYLOAD_BYTES = (
    INPUT_SIZE * HIDDEN_SIZE * 2
    + HIDDEN_SIZE * 2
    + 2 * HIDDEN_SIZE * 2
    + 4
)
TOTAL_FILE_BYTES = HEADER_SIZE + PAYLOAD_BYTES

PIECE_TO_TYPE = {
    "P": (0, 0), "N": (0, 1), "B": (0, 2), "R": (0, 3), "Q": (0, 4), "K": (0, 5),
    "p": (1, 0), "n": (1, 1), "b": (1, 2), "r": (1, 3), "q": (1, 4), "k": (1, 5),
}


def fnv1a_64(data: bytes) -> int:
    h = 14695981039346656037
    mask = (1 << 64) - 1
    for b in data:
        h ^= b
        h = (h * 1099511628211) & mask
    return h


def fen_to_features(fen: str) -> Tuple[List[int], List[int], int]:
    """Returns (white_features, black_features, stm) where stm is 0=White, 1=Black."""
    parts = fen.strip().split()
    board_str = parts[0]
    stm = 0 if parts[1] == "w" else 1

    w_feats: List[int] = []
    b_feats: List[int] = []

    rank = 7
    file_idx = 0
    for ch in board_str:
        if ch == "/":
            rank -= 1
            file_idx = 0
        elif ch.isdigit():
            file_idx += int(ch)
        else:
            p_color, p_type = PIECE_TO_TYPE[ch]
            sq = (rank << 3) | file_idx
            # White perspective
            w_rel_c = 0 if p_color == 0 else 1
            w_feats.append(w_rel_c * 384 + p_type * 64 + sq)
            # Black perspective (rank flip)
            b_rel_c = 0 if p_color == 1 else 1
            b_feats.append(b_rel_c * 384 + p_type * 64 + (sq ^ 56))
            file_idx += 1

    return w_feats, b_feats, stm


@dataclass
class WFNNWeights:
    ft_weight: np.ndarray  # int16 (768, 256)
    ft_bias: np.ndarray    # int16 (256,)
    out_weight: np.ndarray # int16 (512,)
    out_bias: int          # int32
    flags: int = 0
    description: str = ""

    def evaluate_fen_int(self, fen: str) -> int:
        """Exact integer evaluation matching C++ nnue::Network::evaluate."""
        w_feats, b_feats, stm = fen_to_features(fen)
        w_acc = self.ft_bias.astype(np.int32).copy()
        b_acc = self.ft_bias.astype(np.int32).copy()
        for f in w_feats:
            w_acc += self.ft_weight[f].astype(np.int32)
        for f in b_feats:
            b_acc += self.ft_weight[f].astype(np.int32)

        # Clip to int16 wrap semantics (normally well within range)
        w_acc = w_acc.astype(np.int16)
        b_acc = b_acc.astype(np.int16)

        us = w_acc if stm == 0 else b_acc
        them = b_acc if stm == 0 else w_acc

        vu = np.clip(us.astype(np.int64), 0, QA)
        vt = np.clip(them.astype(np.int64), 0, QA)
        s = int(
            np.sum((vu * vu) * self.out_weight[:HIDDEN_SIZE].astype(np.int64))
            + np.sum((vt * vt) * self.out_weight[HIDDEN_SIZE:].astype(np.int64))
        )
        # C++ integer truncation toward zero for (sum / QA)
        q = int(s / QA)
        total = q + int(self.out_bias)
        cp = int((total * SCALE) / (QA * QB))
        return max(-30871, min(30871, cp))

    def to_bytes(self) -> bytes:
        payload = b"".join([
            self.ft_weight.astype("<i2").tobytes(order="C"),
            self.ft_bias.astype("<i2").tobytes(order="C"),
            self.out_weight.astype("<i2").tobytes(order="C"),
            struct.pack("<i", int(self.out_bias)),
        ])
        assert len(payload) == PAYLOAD_BYTES
        checksum = fnv1a_64(payload)
        desc = self.description.encode("utf-8")[:63].ljust(64, b"\x00")
        hdr = struct.pack(
            HEADER_FMT,
            WFNN_MAGIC,
            WFNN_VERSION,
            INPUT_SIZE,
            HIDDEN_SIZE,
            QA,
            QB,
            SCALE,
            int(self.flags),
            checksum,
            desc,
        )
        return hdr + payload

    def save(self, path: str) -> None:
        data = self.to_bytes()
        assert len(data) == TOTAL_FILE_BYTES
        with open(path, "wb") as f:
            f.write(data)

    @classmethod
    def load(cls, path: str) -> "WFNNWeights":
        with open(path, "rb") as f:
            data = f.read()
        if len(data) != TOTAL_FILE_BYTES:
            raise ValueError(f"Invalid size: {len(data)} != {TOTAL_FILE_BYTES}")
        magic, version, inp, hid, qa, qb, scale, flags, chk, desc = struct.unpack(
            HEADER_FMT, data[:HEADER_SIZE]
        )
        if magic != WFNN_MAGIC or version != WFNN_VERSION:
            raise ValueError("Invalid WFNN header magic/version")
        if inp != INPUT_SIZE or hid != HIDDEN_SIZE or qa != QA or qb != QB or scale != SCALE:
            raise ValueError("Incompatible WFNN architecture/quantization")
        payload = data[HEADER_SIZE:]
        if fnv1a_64(payload) != chk:
            raise ValueError("WFNN payload checksum mismatch")

        off = 0
        ft_w = np.frombuffer(payload, dtype="<i2", count=INPUT_SIZE * HIDDEN_SIZE, offset=off).reshape(
            (INPUT_SIZE, HIDDEN_SIZE)
        ).copy()
        off += INPUT_SIZE * HIDDEN_SIZE * 2
        ft_b = np.frombuffer(payload, dtype="<i2", count=HIDDEN_SIZE, offset=off).copy()
        off += HIDDEN_SIZE * 2
        out_w = np.frombuffer(payload, dtype="<i2", count=2 * HIDDEN_SIZE, offset=off).copy()
        off += 2 * HIDDEN_SIZE * 2
        (out_b,) = struct.unpack_from("<i", payload, off)
        return cls(
            ft_weight=ft_w,
            ft_bias=ft_b,
            out_weight=out_w,
            out_bias=out_b,
            flags=flags,
            description=desc.split(b"\x00", 1)[0].decode("utf-8", errors="replace"),
        )
