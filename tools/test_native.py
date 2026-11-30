#!/usr/bin/env python3
"""Compile the real domain code, run tests, then validate a complete JSONL demo.

No ESP32, PlatformIO, Python dependencies or internet needed; requires g++/clang++.
Set CXX to a compiler path when needed (Windows: use an installed MinGW compiler).
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / ".build"
CORE = ROOT / "lib/SmartBoxCore/src"


def compile_program(source: Path, output: Path) -> None:
    compiler = os.environ.get("CXX") or shutil.which("g++") or shutil.which("clang++")
    if not compiler:
        raise RuntimeError("C++ compiler not found. Install g++/clang++ or set CXX.")
    subprocess.run([
        compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror", "-pedantic",
        "-I", str(CORE), "-I", str(ROOT / "config"),
        str(CORE / "SmartBoxCore.cpp"), str(CORE / "Telemetry.cpp"),
        str(source), "-o", str(output),
    ], check=True)


def main() -> None:
    BUILD.mkdir(exist_ok=True)
    suffix = ".exe" if os.name == "nt" else ""
    test_exe = BUILD / ("test_core" + suffix)
    demo_exe = BUILD / ("smartbox_demo" + suffix)
    compile_program(ROOT / "test/native/test_core.cpp", test_exe)
    result = subprocess.run([str(test_exe)], text=True, capture_output=True, check=True)
    print(result.stdout, end="")
    compile_program(ROOT / "tools/simulate.cpp", demo_exe)
    result = subprocess.run([str(demo_exe)], text=True, capture_output=True, check=True)
    records = [json.loads(line, parse_constant=lambda value: (_ for _ in ()).throw(ValueError(value)))
               for line in result.stdout.splitlines()]
    assert len(records) == 161
    at = {r["uptime_ms"]: r for r in records}
    expected = {
        0: "monitoring", 19000: "monitoring", 49000: "monitoring",
        50000: "condition_warning", 79000: "condition_warning", 80000: "monitoring",
        90000: "sensor_fault", 100000: "monitoring", 125000: "condition_warning",
        155000: "monitoring",
    }
    for timestamp, status in expected.items():
        assert at[timestamp]["status"] == status, (timestamp, at[timestamp])
    assert all(r["simulated"] is True and r["food_safety_verified"] is False for r in records)
    assert all(r["temperature_c"] is None for r in records if 90000 <= r["uptime_ms"] < 100000)
    assert at[50000]["alarm_mask"] == 2
    assert at[125000]["alarm_mask"] == 8
    (BUILD / "demo.jsonl").write_text(result.stdout, encoding="utf-8")
    print("PASS end-to-end scenario: 161 valid JSON records and 10 expected states")
    compiler = os.environ.get("CXX") or shutil.which("g++") or shutil.which("clang++")
    for flags, message in [
        (["-DSMARTBOX_MQ135=1"], "Confirm MQ135 AO divider"),
        (["-DSMARTBOX_WIFI=1", "-DSMARTBOX_MQ135=1", "-DSMARTBOX_MQ_WIRING_CONFIRMED=1"], "only supported in the deep-sleep cycle"),
    ]:
        guard = subprocess.run([
            compiler, "-std=c++17", "-fsyntax-only", "-x", "c++", "-I", str(ROOT / "config"),
            *flags, "-",
        ], input='#include "DeviceConfig.h"\n', text=True, capture_output=True)
        assert guard.returncode != 0 and message in guard.stderr, guard.stderr
    print("PASS compile-time guards: unconfirmed MQ135 wiring and MQ135 in the Wi-Fi demo rejected")


if __name__ == "__main__":
    try:
        main()
    except (AssertionError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"FAILED: {exc}", file=sys.stderr)
        if isinstance(exc, subprocess.CalledProcessError):
            print(exc.stdout or "", file=sys.stderr)
            print(exc.stderr or "", file=sys.stderr)
        sys.exit(1)
