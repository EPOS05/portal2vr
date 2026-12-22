# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Minimal parser for Valve's KeyValues ("VDF") text format - enough for libraryfolders.vdf / appmanifest_*.acf."""
from __future__ import annotations

from typing import Dict, List, Tuple, Union

VdfValue = Union[str, Dict[str, "VdfValue"]]


def _tokenize(text: str) -> List[Tuple[str, str]]:
    tokens: List[Tuple[str, str]] = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c in " \t\r\n":
            i += 1
        elif c == "/" and text[i:i + 2] == "//":
            while i < n and text[i] != "\n":
                i += 1
        elif c == "{":
            tokens.append(("{", c)); i += 1
        elif c == "}":
            tokens.append(("}", c)); i += 1
        elif c == '"':
            i += 1
            buf = []
            while i < n and text[i] != '"':
                if text[i] == "\\" and i + 1 < n:
                    nxt = text[i + 1]
                    buf.append({"n": "\n", "t": "\t", "\\": "\\", '"': '"'}.get(nxt, "\\" + nxt))
                    i += 2
                else:
                    buf.append(text[i]); i += 1
            i += 1  # closing quote
            tokens.append(("s", "".join(buf)))
        else:  # unquoted token
            j = i
            while j < n and text[j] not in " \t\r\n{}\"":
                j += 1
            tokens.append(("s", text[i:j])); i = j
    return tokens


def parse_vdf(text: str) -> Dict[str, VdfValue]:
    tokens = _tokenize(text)
    pos = 0

    def parse_object() -> Dict[str, VdfValue]:
        nonlocal pos
        obj: Dict[str, VdfValue] = {}
        while pos < len(tokens):
            kind, value = tokens[pos]
            if kind == "}":
                pos += 1
                return obj
            if kind != "s":  # stray brace, skip
                pos += 1
                continue
            key = value
            pos += 1
            if pos >= len(tokens):
                break
            kind2, value2 = tokens[pos]
            if kind2 == "{":
                pos += 1
                obj[key] = parse_object()
            elif kind2 == "s":
                obj[key] = value2
                pos += 1
        return obj

    return parse_object()
