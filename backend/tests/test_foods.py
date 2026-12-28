from pathlib import Path
import re

import pytest

import foods


def test_the_names_are_the_same_as_in_the_app():
    """The picture and the storage time of a name must belong to the same food."""
    source = (Path(__file__).resolve().parents[1] / "webapp/js/box.js").read_text()
    table = source[source.index("const FOODS"):source.index("}).map(")]
    assert dict(re.findall(r"(\w+): '([^']+)'", table)) == {key: food.names for key, food in foods.FOODS.items()}
    other = re.search(r"const OTHER = /(.+)/;", source)[1]
    assert other == foods.OTHER.pattern


@pytest.mark.parametrize("name, food", [
    ("Patates", "potato"), ("ŞEFTALİ", "peach"), ("Süt", "milk"), ("IZGARA BALIK", "fish"), ("chicken eggs", "egg"),
    ("tavuk eti", "chicken"), ("Cherry tomatoes", "tomato"), ("Domatesler", "tomato"),
])
def test_names_in_two_languages(name, food):
    assert foods.find_food(name) is foods.FOODS[food]


@pytest.mark.parametrize("name", ["Kıyma", "ground beef", "Minced meat"])
def test_ground_meat_keeps_shorter(name):
    assert foods.find_food(name).days == (1, 2)


@pytest.mark.parametrize("name", ["Pizza", "Zeytinyağı", "peanut butter", "Sütlaç", ""])
def test_unknown_foods(name):
    assert foods.find_food(name) is None


def test_every_time_is_a_range():
    assert len(foods.FOODS) == 41
    assert all(0 < f.days[0] <= f.days[1] for f in foods.FOODS.values() if f.days)
    assert [key for key, f in foods.FOODS.items() if not f.days] == ["milk"]
