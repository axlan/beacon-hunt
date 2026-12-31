"""Hears over MQTT what the toy hears, in a thread of its own.

The toy publishes every smooth_ms, as the signal hardly changes in less."""

from __future__ import annotations

import json
import queue
import threading
import time
from collections.abc import Callable
from dataclasses import dataclass

from espet import discover, settings
from espet.broker import Broker
from espet.errors import EspetError, NotFound

STEPS = [200, 500, 1000, 2000, 5000, 10000]  # ms. The first is the shortest period, the last the most that smooth_ms can be
RETRY = 2  # seconds


@dataclass(frozen=True)
class Reading:
    at: int  # ms since the start, a multiple of the period while that stays the same
    target: int = 0
    label: str = ""
    rssi: int | None = None  # None: not heard
    percent: int = 0
    error: str = ""  # nothing came from the toy
    smooth: int = 1000  # the toy's smooth_ms
    beacons: int = 1  # how many there are to select

    @property
    def period(self) -> int:
        return max(STEPS[0], self.smooth)


def step(smooth: int, by: int) -> int:
    """The next longer or shorter smooth_ms."""
    if by > 0:
        return min((s for s in STEPS if s > smooth), default=smooth)
    return max((s for s in STEPS if s < smooth), default=smooth)


def connect() -> Broker:
    return Broker(settings.load().mqtt)


def find(broker: Broker, name: str) -> str:
    """The ID of a device, given as that or a part of it. One that is online goes first."""
    devices = discover.on_broker(broker)
    online = [d for d in devices if d.mqtt and name in d.id]
    return discover.pick(online or devices, name).id


class Listener:
    def __init__(self, name: str, report: Callable[[Reading], None], connect: Callable[[], Broker] = connect):
        self._name, self._report, self._connect = name, report, connect
        self._commands: queue.Queue[tuple[str, dict]] = queue.Queue()
        self._stop = False
        self._start = time.monotonic()
        self._last = Reading(0)

    def start(self) -> None:
        # A daemon, so that quitting does not wait for the broker.
        threading.Thread(target=self._run, daemon=True).start()

    def stop(self) -> None:
        self._stop = True

    # The toy publishes at once after these, which shows the result.

    def select(self, target: int) -> None:
        self._commands.put(("hunt", {"target": target}))

    def set_smooth(self, ms: int) -> None:
        self._commands.put(("config-set", {"smooth_ms": ms}))

    def _run(self) -> None:
        while not self._stop:
            try:
                with self._connect() as broker:
                    self._listen(broker, find(broker, self._name))
            except (EspetError, OSError) as e:
                self._tell({}, str(e) or type(e).__name__)
                time.sleep(RETRY)

    def _listen(self, broker: Broker, id: str) -> None:
        state, status = f"pet/{id}/hunt", f"pet/{id}/status"
        broker.subscribe(state, status)
        while not self._commands.empty():
            self._commands.get()  # from before the connection was lost
        silent_since, online = time.monotonic(), True
        while not self._stop:
            if not broker.client.is_connected():
                raise NotFound("lost the connection to the MQTT broker")
            while not self._commands.empty():
                name, args = self._commands.get()
                broker.publish(f"pet/{id}/cmd/{name}", json.dumps(args))
            try:
                topic, payload = broker.messages.get(timeout=0.05)
            except queue.Empty:
                topic, payload = "", b""
            now = time.monotonic()
            if topic == status:
                online = payload == b"online"
                if not online:
                    self._tell({}, f"{id} is offline")
            elif topic == state:
                try:
                    self._tell(json.loads(payload))
                except (ValueError, TypeError, AttributeError):
                    continue  # not from this toy
                silent_since, online = now, True
            elif now - silent_since > max(3, 3 * self._last.period / 1000):
                silent_since = now
                self._tell({}, f"{id} publishes nothing. Is its firmware up to date?" if online else f"{id} is offline")

    def _tell(self, state: dict, error: str = "") -> None:
        last = self._last
        smooth = state.get("smooth_ms", last.smooth)
        period = Reading(0, smooth=smooth).period
        # To the nearest period, as messages come a little early or late.
        passed = (time.monotonic() - self._start) * 1000 - last.at
        at = last.at + max(0, round(passed / period)) * period
        self._last = Reading(
            at, state.get("target", 0), state.get("label", ""), state.get("rssi"), state.get("percent", 0), error, smooth, state.get("beacons", 1)
        )
        self._report(self._last)
