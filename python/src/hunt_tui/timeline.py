"""The signal over time: one column per period, the newest on the right."""

from __future__ import annotations

from rich.text import Text
from textual.widget import Widget

from .listener import Reading

LOW, HIGH = -100, -30  # dBm
BLOCKS = " ▁▂▃▄▅▆▇█"
COLORS = ["#3b82f6", "#22b8cf", "#40c057", "#fab005", "#fd7e14", "#fa5252"]  # cold to hot
AXIS = 6  # columns for the labels
KEEP = 5000  # readings


def eighths(rssi: int, rows: int) -> int:
    """Height of a column. At least 1, as it was heard."""
    share = (rssi - LOW) / (HIGH - LOW)
    return max(1, min(rows * 8, round(share * rows * 8)))


def sample(history: list[Reading], columns: int) -> list[Reading | None]:
    """What was known at the end of each period, back from now. None: before the first reading."""
    if not history:
        return []
    now, period = history[-1].at, history[-1].period
    out: list[Reading | None] = []
    i = len(history) - 1
    for n in range(columns):
        while i >= 0 and history[i].at > now - n * period:
            i -= 1
        out.append(history[i] if i >= 0 else None)
    return out[::-1]


def draw(history: list[Reading], width: int, height: int) -> Text:
    columns, rows = width - AXIS, height - 1
    if columns < 1 or rows < 1:
        return Text()
    shown = sample(history, columns)
    pad = columns - len(shown)
    step = max(1, round(rows / 7))
    out = Text(no_wrap=True)
    for row in range(rows):  # from the top
        base = (rows - 1 - row) * 8
        dbm = round(HIGH - (HIGH - LOW) * (row + 0.5) / rows)
        out.append(f"{dbm:4} ┤" if row % step == 0 else "     │", "dim")
        out.append(" " * pad)
        color = COLORS[min(len(COLORS) - 1, (rows - 1 - row) * len(COLORS) // rows)]
        for i, r in enumerate(shown):
            before = shown[i - 1] if i else None
            if r is None or r.error:
                out.append(" ")
            elif r.rssi is not None:
                out.append(BLOCKS[max(0, min(8, eighths(r.rssi, rows) - base))], color)
            elif before and not before.error and before.target != r.target:
                out.append("┊", "dim")  # another beacon was selected
            else:
                out.append("·" if row == rows - 1 else " ", "dim")
        out.append("\n")
    axis = [" "] * columns
    period = history[-1].period / 1000 if history else 1
    for ago in range(0, columns, 15):
        text = f"-{ago * period:g}s" if ago else "now"
        end = columns - ago
        if end >= len(text):
            axis[end - len(text) : end] = text
    out.append(" " * AXIS + "".join(axis), "dim")
    return out


class Timeline(Widget):
    def __init__(self) -> None:
        super().__init__()
        self.history: list[Reading] = []

    def add(self, r: Reading) -> None:
        if self.history and self.history[-1].at == r.at:
            self.history.pop()  # asked again early, after a key
        self.history.append(r)
        del self.history[:-KEEP]
        self.refresh()

    def render(self) -> Text:
        return draw(self.history, self.size.width, self.size.height)
