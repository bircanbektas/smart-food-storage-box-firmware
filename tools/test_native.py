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
    assert len(records) == 32
    at = {r["sequence"]: r for r in records}
    # One reading per wake-up; 2 readings in a row raise / clear a warning.
    expected = {
        1: "monitoring", 3: "monitoring",            # step 2: single hot reading ignored
        5: "monitoring", 6: "condition_warning",     # steps 4-5: 2nd hot reading -> warning
        8: "condition_warning", 9: "monitoring",     # steps 7-8: 2nd normal reading -> clear
        10: "sensor_fault", 11: "monitoring",        # step 9: temperature missing
        12: "monitoring", 13: "condition_warning",   # steps 11-12: humidity 98 %
        15: "condition_warning", 16: "monitoring",   # steps 14-15: back to 65 %
        22: "condition_warning", 29: "condition_warning",  # second round repeats
    }
    for sequence, status in expected.items():
        assert at[sequence]["status"] == status, (sequence, at[sequence])
    assert all(r["simulated"] is True and r["food_safety_verified"] is False for r in records)
    assert at[10]["temperature_c"] is None and at[26]["temperature_c"] is None
    assert at[6]["alarm_mask"] == 2
    assert at[13]["alarm_mask"] == 8
    (BUILD / "demo.jsonl").write_text(result.stdout, encoding="utf-8")
    print("PASS end-to-end scenario: 32 valid JSON records and 14 expected states")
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
