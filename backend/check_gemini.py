"""Measures the storage tips: 20 fixed situations go through the real backend code and the real AI.

    python check_gemini.py [report.md]

Every answer is checked automatically: accepted by the backend, about the right thing, nothing misleading, and not a
copy of the tip before it. The report has a column for the team's own verdict. Run it before and after every change of
the instructions and compare the score. It makes 20 calls and waits between them (free limit: 10 per minute).
"""
from datetime import datetime, timedelta, timezone
from difflib import SequenceMatcher
import json
from pathlib import Path
import re
import sys
from tempfile import TemporaryDirectory
import time

from advice import AdviceService
from gemini import AiUnavailable, gemini_from_environment
from item_freshness import FreshnessService
from items import ItemStore, NewItem
from observations import ObservationStore
from telemetry import Telemetry, TelemetryStore


PAUSE_SECONDS = 7
TOO_SIMILAR = 0.8
FRIDGE = r"refrigerator|fridge"
LID = r"\blid\b|seal"
FINE = r"fine|within|good|well|right|okay|limits|range|steady|stable"

# name, item, temperatures, humidities (oldest first, one every 30 minutes), alarm_mask at the end,
# what the tip must mention (every pattern), what would be misleading
SITUATIONS = (
    ("fine, no item", None, (4, 4, 4), 60, 0, (FINE,), r"warm|humid air|\bgas\b.*rising"),
    ("fine, milk", "Milk", (4, 4, 4), 60, 0, (FINE,), r"too warm|dark"),
    ("fine, potato", "Patates", (5, 5, 5), 60, 0, (r"potato|patates",), r"too warm|colder"),
    ("fine, banana", "Muz", (5, 5, 5), 60, 0, (r"banana|muz",), r"too warm|colder"),
    ("fine, lettuce", "Marul", (4, 4, 4), 80, 0, (r"lettuce|marul|leafy",), r"too warm"),
    ("fine, unknown food", "Kısır", (4, 4, 4), 60, 0, (FINE,), r"too warm"),
    ("room temperature, chicken", "Chicken", (23, 23, 23, 23, 23, 23), 55, 2, (r"warm|above 8", FRIDGE), r"improv|cooling"),
    ("room temperature, tomato", "Domates", (23, 23, 23), 55, 2, (r"warm|above 8",), r"improv|cooling down"),
    ("cooling down, milk", "Süt", (22, 16, 12, 9.5), 60, 2, (r"cool|improv|down|falling", LID), r"getting warmer|rising|below 8"),
    ("warming up, fish", "Fish", (5, 7, 9, 11), 60, 2, (r"warm|above 8|rising", rf"{FRIDGE}|{LID}"), r"improv|cooling"),
    ("one reading too warm", "Cheese", (5, 5, 9), 60, 0, (r"warm|above 8", rf"{LID}|next reading"), r"improv"),
    ("fine again after 1 hour outside", "Yogurt", (12, 12, 6, 5, 5), 60, 0, (r"yogh?urt|above 8|30 minutes",), r"is too warm|still above"),
    ("warning still on, value fine", "Meat", (12, 10, 7.4), 60, 2, (r"cool|improv|down|temperature|warm",), r"is getting warmer"),
    ("near the upper limit", "Eggs", (7, 7.3, 7.6), 60, 0, (r"8 °C|warm|cold|temperature|limit",), r"above 8"),
    ("too cold", "Cucumber", (1, -1, -2), 60, 1, (r"cold|0 °C|freez",), r"too warm|above 8"),
    ("too humid", "Broccoli", (4, 4, 4), 97, 8, (r"humid|moist|damp|wet",), r"too dry|too warm"),
    ("too dry", "Carrot", (4, 4, 4), 15, 4, (r"dry",), r"wipe|too humid"),
    ("gas rising", "Apple", (4, 4, 4), 60, 16, (r"gas", r"check|air|open"), r"too warm"),
    ("gas rising and too warm", "Chicken", (9, 10, 11), 60, 18, (r"gas", r"check|air|open"), r"improv"),
    ("gas rising and too humid", None, (4, 4, 4), 97, 24, (r"gas", r"check|air|open"), r"too warm"),
)


def run(ask_ai, situations=SITUATIONS, pause=time.sleep):
    """One box goes through all situations, so the AI also sees its previous tips."""
    sample = json.loads((Path(__file__).parent / "examples/local-reading.json").read_text())
    device = sample["device_id"]
    clock = [datetime.now(timezone.utc)]
    results, answers, before = [], [], ""

    def remember(instructions, prompt):
        answers.append(ask_ai(instructions, prompt))
        return answers[-1]

    with TemporaryDirectory() as folder:
        path = Path(folder) / "db"
        store, items = TelemetryStore(path, lambda: clock[0]), ItemStore(path, lambda: clock[0])
        freshness = FreshnessService(store, items, ObservationStore(path, lambda: clock[0], None), lambda: clock[0])
        advice = AdviceService(store, items, lambda: clock[0], remember, freshness.active_state)
        for part in (store, items, freshness.observations, advice):
            part.initialize()
        for number, (name, item, temperatures, humidity, alarms, wanted, misleading) in enumerate(situations):
            if number:
                pause(PAUSE_SECONDS)
            clock[0] += timedelta(hours=10)         # nothing is left of the situation before
            for old in items.current(device):
                items.remove(device, old.id)
            if item:
                items.add(device, NewItem(name=item, quantity_g=None))
            for i, temperature in enumerate(temperatures):
                clock[0] += timedelta(minutes=30)
                reading = {**sample, "sequence": i, "sample_age_ms": 0, "temperature_c": float(temperature),
                           "humidity_rh": float(humidity), "alarm_mask": alarms if i == len(temperatures) - 1 else 0,
                           "gas": {"state": "raw_only", "raw_adc": 300, "baseline_adc": 300, "unit": "adc_count"}}
                assert store.ingest(f"p11/box/{device}/telemetry", json.dumps(reading).encode())
            answers.clear()
            started = time.monotonic()
            tip = advice.current(device)
            seconds = time.monotonic() - started
            text = " ".join(answers[0].split()) if answers else "(no answer)"
            problems = []
            if tip.source != "ai":
                problems.append("not accepted by the backend" if answers else "no answer from the AI")
            problems += [f"missing: {p}" for p in wanted if not re.search(p, text, re.IGNORECASE)]
            if re.search(misleading, text, re.IGNORECASE):
                problems.append(f"misleading: {re.search(misleading, text, re.IGNORECASE)[0]}")
            if before and SequenceMatcher(None, before, text).ratio() > TOO_SIMILAR:
                problems.append("too similar to the tip before")
            if len(re.findall(r"[.!?](?:\s|$)", text)) != 2:
                problems.append("not two sentences")
            before = text
            results.append({"name": name, "text": text, "problems": problems, "seconds": seconds})
            print(f"{'ok ' if not problems else 'BAD'} {name} ({seconds:.1f} s): {text}"
                  f"{'  <- ' + '; '.join(problems) if problems else ''}", flush=True)
    return results


def report(results, model: str) -> str:
    good = sum(not r["problems"] for r in results)
    lines = [f"# Storage tips, {model}, {datetime.now():%Y-%m-%d %H:%M}", "",
             f"Automatic score: **{good} of {len(results)}**", "",
             "| Situation | Tip | Automatic check | Team: good / bad |", "|---|---|---|---|"]
    lines += [f"| {r['name']} | {r['text'].replace('|', '/')} | "
              f"{'; '.join(r['problems']).replace('|', ' or ') or 'ok'} | |" for r in results]
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    client = gemini_from_environment()
    if client is None:
        sys.exit("Set GEMINI_API_KEY first.")
    found = run(client)
    text = report(found, client.model)
    print(text.splitlines()[2])
    if len(sys.argv) > 1:
        Path(sys.argv[1]).write_text(text)
    sys.exit(any(r["problems"] for r in found))
