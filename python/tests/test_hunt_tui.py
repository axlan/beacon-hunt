import asyncio
import json
import queue
import threading
import time

import pytest
from espet.errors import EspetError, NotFound

from hunt_tui.app import HuntApp
from hunt_tui.listener import Reading, find, step
from hunt_tui.timeline import AXIS, KEEP, Timeline, draw, sample


class Toy:
    """A toy and the broker between."""

    LABELS = ["key", "star", "ghost"]

    def __init__(self):
        self.target, self.smooth, self.silent, self.up, self.connections = 0, 500, False, True, 0
        self.others = {}
        self.messages = queue.Queue()
        self.client = self
        self.quit = threading.Event()
        self.wake = threading.Event()
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        while not self.quit.is_set():
            if not self.silent:
                self.send()
            self.wake.wait(max(200, self.smooth) / 1000)
            self.wake.clear()

    def send(self):
        heard = {"heard": True, "rssi": -40, "percent": 90} if self.target == 0 else {"heard": False}
        state = {"target": self.target, "label": self.LABELS[self.target], "beacons": 3, "smooth_ms": self.smooth, **heard}
        self.messages.put(("pet/toy-000001/hunt", json.dumps(state).encode()))

    # What the app uses of a Broker.

    def __enter__(self):
        if not self.up:
            raise NotFound("cannot reach the MQTT broker")
        self.connections += 1
        return self

    def __exit__(self, *_):
        pass

    def is_connected(self):
        return self.up

    def collect(self, seconds):
        return {"toy-000001": {"info": {}, "online": True}, **self.others}

    def subscribe(self, *topics):
        assert topics == ("pet/toy-000001/hunt", "pet/toy-000001/status")

    def publish(self, topic, payload):
        args = json.loads(payload)
        if topic == "pet/toy-000001/cmd/hunt":
            self.target = args["target"]
        else:
            assert topic == "pet/toy-000001/cmd/config-set"
            self.smooth = args["smooth_ms"]
        self.wake.set()


@pytest.fixture(autouse=True)
def no_cache(monkeypatch, tmp_path):
    monkeypatch.setenv("XDG_CACHE_HOME", str(tmp_path))  # of device IDs, which finding one writes


@pytest.fixture
def toy():
    t = Toy()
    yield t
    t.quit.set()


def lines(history, width=AXIS + 5, height=8):
    return draw(history, width, height).plain.split("\n")


def test_the_newest_reading_is_on_the_right():
    out = lines([Reading(0, rssi=-100), Reading(1000), Reading(2000, error="off"), Reading(3000, rssi=-30)])
    assert [row[-1] for row in out[:-1]] == ["█"] * 7
    assert out[-2][AXIS:] == " ▁· █"
    assert out[-1].endswith("now")
    assert all(len(row) == AXIS + 5 for row in out)


def test_selecting_another_beacon_is_marked():
    out = lines([Reading(0, target=0, rssi=-60), Reading(1000, target=1), Reading(2000, target=1)])
    assert [row[-2] for row in out[:-1]] == ["┊"] * 7


def test_a_tiny_terminal_draws_nothing():
    assert lines([Reading(0, rssi=-50)], 3, 1) == [""]


def test_columns_are_periods():
    slow = [Reading(0, rssi=-50), Reading(1000, rssi=-51), Reading(3000, rssi=-53), Reading(4000, error="off"), Reading(6000, rssi=-56)]
    assert [r and (r.error or r.rssi) for r in sample(slow, 8)] == [None, -50, -51, -51, -53, "off", "off", -56]
    # Faster from here: the earlier readings get wider, and the other way around.
    assert [r.error or r.rssi for r in sample([*slow, Reading(6500, rssi=-57, smooth=500)], 4)] == ["off", "off", -56, -57]
    fast = [Reading(n * 500, rssi=-n - 1, smooth=500) for n in range(5)]
    assert [r.rssi for r in sample(fast, 5)] == [-1, -2, -3, -4, -5]
    assert [r and r.rssi for r in sample([*fast, Reading(4000, rssi=-9, smooth=2000)], 4)] == [None, -1, -5, -9]
    assert "-30s" in draw([Reading(0, smooth=2000)], 40, 8).plain


def test_readings_replace_and_expire():
    t = Timeline()
    t.add(Reading(0, rssi=-50))
    t.add(Reading(0, rssi=-51))
    assert [r.rssi for r in t.history] == [-51]
    for n in range(KEEP):
        t.add(Reading(1000 + n, rssi=-60))
    assert len(t.history) == KEEP and t.history[0].rssi == -60


def test_steps_of_smooth_ms():
    assert [step(ms, 1) for ms in (0, 200, 700, 10000)] == [200, 500, 1000, 10000]
    assert [step(ms, -1) for ms in (0, 200, 700, 10000)] == [0, 200, 500, 5000]
    assert Reading(0, smooth=0).period == 200


def test_a_device_that_is_online_goes_first(toy):
    toy.others = {"toy-000002": {"info": {}, "online": False}}
    assert find(toy, "toy") == "toy-000001"
    assert find(toy, "02") == "toy-000002"
    toy.others["toy-000002"]["online"] = True
    with pytest.raises(EspetError, match="several"):
        find(toy, "toy")


def test_app(toy):
    async def use():
        app = HuntApp("toy", connect=lambda: toy)

        async def until(ready):
            end = time.monotonic() + 8
            while not ready():
                assert time.monotonic() < end, app.query_one("#summary").render()
                await pilot.pause(0.02)

        async def shows(text):
            await until(lambda: text in str(app.query_one("#summary").render()))

        async with app.run_test() as pilot:
            await shows("-40 dBm")
            assert app.sub_title == "smooth_ms 500, published every 0.5 s"
            await pilot.press("up", "up")
            await until(lambda: toy.smooth == 2000 and "2000" in app.sub_title)
            await pilot.press("down", "down", "down", "down")
            await until(lambda: app.sub_title == "smooth_ms 200, published every 0.2 s")
            await pilot.press("right")
            await shows("star")
            await shows("not heard")
            await pilot.press("right", "right")  # past the last one
            await shows("key")
            await pilot.press("left")
            await shows("ghost")
            toy.messages.put(("pet/toy-000001/hunt", b"not JSON"))
            toy.silent = True
            await shows("publishes nothing")
            toy.messages.put(("pet/toy-000001/status", b"offline"))
            await shows("is offline")
            toy.silent = False
            await shows("ghost")
            toy.up = False
            await shows("lost the connection")
            toy.up = True
            await shows("ghost")
            assert toy.connections == 2

    asyncio.run(use())
