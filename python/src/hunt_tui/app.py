"""Shows the signal of the beacon that the toy searches for."""

from __future__ import annotations

import argparse
import os
from collections.abc import Callable

from rich.text import Text
from textual.app import App, ComposeResult
from textual.message import Message
from textual.widgets import Footer, Header, Static

from .listener import Listener, Reading, connect, step
from .timeline import Timeline

BAR = 30


def summary(r: Reading) -> Text:
    if r.error:
        return Text(r.error, "red")
    text = Text.assemble((r.label, "bold"), f"  (beacon {r.target})   ")
    if r.rssi is None:
        return text.append("not heard", "dim")
    lit = round(r.percent * BAR / 100)
    return text.append(f"{r.rssi} dBm   ").append("█" * lit, "yellow").append("░" * (BAR - lit), "dim").append(f" {r.percent}%")


class HuntApp(App):
    CSS = "#summary { height: 3; padding: 1 2; } Timeline { height: 1fr; padding: 0 1; }"
    BINDINGS = [("right,n", "move(1)", "Next beacon"), ("left,p", "move(-1)", "Previous beacon"),
                ("up,plus", "smooth(1)", "Slower, smoother"), ("down,minus", "smooth(-1)", "Faster"), ("q", "quit", "Quit")]

    class Got(Message):
        def __init__(self, reading: Reading) -> None:
            super().__init__()
            self.reading = reading

    def __init__(self, name: str, connect: Callable = connect) -> None:
        super().__init__()
        self.title = f"Beacon hunt: {name}"
        self.last: Reading | None = None  # None: nothing comes from the toy
        self.target = 0  # the last one asked for, and the same for smooth_ms
        self.smooth = 0
        self.listener = Listener(name, lambda r: self.post_message(self.Got(r)), connect)

    def compose(self) -> ComposeResult:
        yield Header()
        yield Static("Connecting", id="summary")
        yield Timeline()
        yield Footer()

    def on_mount(self) -> None:
        self.listener.start()

    def on_unmount(self) -> None:
        self.listener.stop()

    def on_hunt_app_got(self, message: Got) -> None:
        r = message.reading
        self.last = None if r.error else r
        if self.last:
            self.target, self.smooth = r.target, r.smooth
            self.sub_title = f"smooth_ms {r.smooth}, published every {r.period / 1000:g} s"
        self.query_one("#summary", Static).update(summary(r))
        self.query_one(Timeline).add(r)

    def action_move(self, by: int) -> None:
        if self.last:
            self.target = (self.target + by) % self.last.beacons  # so that quick presses add up
            self.listener.select(self.target)

    def action_smooth(self, by: int) -> None:
        if self.last and (ms := step(self.smooth, by)) != self.smooth:
            self.smooth = ms
            self.listener.set_smooth(ms)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    default = os.environ.get("DEVICE_ID") or "beacon-hunt"
    parser.add_argument("device", nargs="?", default=default, help="ID, or a unique part of it (default: $DEVICE_ID, now %(default)s)")
    HuntApp(parser.parse_args().device).run()


if __name__ == "__main__":
    main()
