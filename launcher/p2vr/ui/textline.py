# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""What one line of editable text does with the keyboard: the text, the cursor and the selection. No Tk here."""
from __future__ import annotations

from typing import Tuple


class TextLine:
    def __init__(self, text: str = "") -> None:
        self.set(text)

    def set(self, text: str) -> None:
        self.text = text
        self.cursor = self.anchor = len(text)       # anchor: the other end of the selection

    def selection(self) -> Tuple[int, int]:
        return min(self.cursor, self.anchor), max(self.cursor, self.anchor)

    def selected(self) -> str:
        a, b = self.selection()
        return self.text[a:b]

    def move(self, to: int, select: bool = False) -> None:
        self.cursor = max(0, min(len(self.text), to))
        if not select:
            self.anchor = self.cursor

    def select_all(self) -> None:
        self.anchor, self.cursor = 0, len(self.text)

    def insert(self, new: str) -> None:
        """Type or paste over the selection."""
        a, b = self.selection()
        new = " ".join(new.splitlines())
        self.text = self.text[:a] + new + self.text[b:]
        self.move(a + len(new))

    def word(self, step: int) -> int:
        """Where the cursor lands when jumping a word to the left (step -1) or right (+1)."""
        i, t = self.cursor, self.text
        if step < 0:
            while i > 0 and t[i - 1] == " ":
                i -= 1
            while i > 0 and t[i - 1] != " ":
                i -= 1
        else:
            while i < len(t) and t[i] != " ":
                i += 1
            while i < len(t) and t[i] == " ":
                i += 1
        return i

    def key(self, keysym: str, char: str, ctrl: bool = False, shift: bool = False) -> bool:
        """One key press. False if it is not for the text (Escape, Tab, ...)."""
        a, b = self.selection()
        if keysym in ("Left", "Right"):
            step = -1 if keysym == "Left" else 1
            if ctrl:
                self.move(self.word(step), shift)
            elif a != b and not shift:
                self.move(a if step < 0 else b)
            else:
                self.move(self.cursor + step, shift)
        elif keysym in ("Home", "End"):
            self.move(0 if keysym == "Home" else len(self.text), shift)
        elif keysym in ("BackSpace", "Delete"):
            if a == b:
                step = -1 if keysym == "BackSpace" else 1
                self.move(self.word(step) if ctrl else self.cursor + step, True)
            self.insert("")
        elif char and char.isprintable():           # also AltGr letters, which come with Ctrl held
            self.insert(char)
        else:
            return False
        return True
