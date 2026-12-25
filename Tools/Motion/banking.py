"""Measure Pip's additive lean, including a reversal and a stationary swivel."""

import argparse
import json
from pathlib import Path

import numpy as np


def read(folder):
    paw = np.genfromtxt(folder / "paws.csv", names=True, delimiter=",")
    test = np.genfromtxt(folder / "flight.csv", names=True, delimiter=",")
    if len(paw) != len(test) or not np.array_equal(test["frame"], paw["tick"]):
        raise ValueError("Need continuous paw and flight probes")
    return paw[:-1], test[:-1]


def banking(folder):
    data, control = read(folder)
    packet = control["take"].astype(int)
    if not np.array_equal(np.unique(packet), np.arange(4)):
        raise ValueError("Use the four lean trials")
    delta = np.median(np.diff(data["time"]))
    speed = control["forward_speed"]
    load = data["turn_load"]
    bank = data["bank"]
    riding = (data["boarding"] > 0.999) & (data["hop"] >= 1.0)
    fast = (speed > 54) & riding
    hands = data["skull_y"] - data["rump_y"]
    spine = data["chest_y"] - data["rump_y"]
    tail = data["tail_y"] - data["tail_base_y"]
    hold = (
        fast
        & (abs(bank) > 0.84)
        & (load * bank > 0.0)
        & (abs(data["tail_delay"]) > 0.707)
    )

    def span(signal):
        return round(
            float(
                1000
                * (
                    np.median(signal[hold & (bank > 0)])
                    - np.median(signal[hold & (bank < 0)])
                )
            ),
            2,
        )

    turn = fast & (packet == 0)

    def crossing(signal):
        prev = (signal[:-1] >= 0.0) & (signal[1:] < 0.0)
        index = np.flatnonzero(prev & turn[:-1] & turn[1:])
        if not len(index):
            raise ValueError("Missing reversal")
        k = index[0]
        return float((k + signal[k] / (signal[k] - signal[k + 1])) * delta)

    lead = crossing(data["lead"])
    body = crossing(bank)
    tip = crossing(data["tail_delay"])

    def peak(signal):
        return round(float(np.max(np.abs(signal))), 5)

    report = {
        "samples": len(data),
        "hz": round(1.0 / delta),
        "reversing_samples": int(turn.sum()),
        "under_load": int(hold.sum()),
        "head_across_mm": span(hands),
        "chest_across_mm": span(spine),
        "tail_across_mm": span(tail),
        "turn_in_place": peak(bank[(packet == 2) & (speed < 0.1)]),
        "planted_paw_error_mm": peak(1000 * data["pad_drift"][riding]),
        "shoulder_slide_mm": peak(1000 * data["shoulder_slide"]),
        "max_bank_rate": peak(np.diff(bank[turn]) / delta),
        "head_lead_ms": round((body - lead) * 1000, 2),
        "tail_lag_ms": round((tip - body) * 1000, 2),
    }
    print(json.dumps(report))
    if not (
        report["head_across_mm"] > 52
        and report["chest_across_mm"] > 28
        and report["tail_across_mm"] < -65
        and report["turn_in_place"] < 0.004
        and report["planted_paw_error_mm"] < 1
        and report["shoulder_slide_mm"] < 22
        and report["max_bank_rate"] < 12
        and 10 < report["head_lead_ms"] < 96
        and 95 < report["tail_lag_ms"] < 320
    ):
        raise ValueError("Check turn response and contact")
    (folder / "banking.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    apr = argparse.ArgumentParser(description=__doc__)
    apr.add_argument("folder", type=Path, nargs="+")
    for folder in apr.parse_args().folder:
        banking(folder)
