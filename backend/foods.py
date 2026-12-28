"""The 41 foods the app draws: how to recognise their names, and how long they usually keep in a refrigerator."""
import re
from typing import NamedTuple
import unicodedata


# USDA FSIS FoodKeeper data, version 128 (public domain), read on 28.12.2026. `row` is the product ID in that data.
SOURCE = "USDA FoodKeeper"
SOURCE_URL = "https://www.foodsafety.gov/keep-food-safe/foodkeeper-app"


class Food(NamedTuple):
    names: str                          # English and Turkish, without accents
    days: tuple[int, int] | None        # usual time in the refrigerator; None: the date on the package counts
    row: int
    note: str = ""                      # what the time is about, when the name alone is not clear
    perishable: bool = False            # should not be out of the refrigerator for more than 2 hours


# The names are the same as in webapp/js/box.js (tests/test_foods.py compares them). The first match wins.
FOODS = {
    "tomato": Food("tomato|domates", (7, 7), 306, "ripe, outside the refrigerator"),
    "potato": Food("potato|patates", (7, 14), 297, "better in a cool, dark place"),
    "onion": Food("onion|sogan", (60, 60), 294),
    "garlic": Food("garlic|sarimsak", (3, 14), 285, "single cloves"),
    "carrot": Food("carrot|havuc", (14, 21), 279),
    "cucumber": Food("cucumber|salatalik|hiyar", (4, 6), 283),
    "zucchini": Food("zucchini|courgette|kabak", (4, 5), 302),
    "pepper": Food("pepper|biber", (4, 14), 296),
    "eggplant": Food("eggplant|aubergine|patlican", (4, 7), 284),
    "broccoli": Food("broccoli|brokoli", (3, 5), 276),
    "cauliflower": Food("cauliflower|karnabahar", (3, 5), 280),
    "mushroom": Food("mushroom|mantar", (3, 7), 292),
    "lettuce": Food("lettuce|marul", (3, 7), 291, "leaf lettuce"),
    "cabbage": Food("cabbage|lahana", (7, 14), 278),
    "corn": Food("corn|sweetcorn|misir", (1, 2), 282, "on the cob"),
    "bean": Food("bean|fasulye", (3, 5), 273, "green beans"),
    "apple": Food("apple|elma", (28, 42), 248),
    "orange": Food("orange|mandarin|tangerine|portakal|mandalina", (10, 21), 256),
    "lemon": Food("lemon|limon", (10, 21), 256),
    "banana": Food("banana|muz", (3, 3), 251, "ripe"),
    "pear": Food("pear|armut", (3, 5), 266, "ripe"),
    "peach": Food("peach|nectarine|seftali|nektarin", (3, 5), 266, "ripe"),
    "apricot": Food("apricot|kayisi", (2, 5), 249, "ripe"),
    "plum": Food("plum|erik", (3, 5), 266, "ripe"),
    "strawberry": Food("strawberry|strawberries|cilek", (2, 3), 481),
    "grape": Food("grape|uzum", (7, 7), 261),
    "cherry": Food("cherry|cherries|kiraz|visne", (2, 3), 483),
    "kiwi": Food("kiwi|kivi", (3, 6), 263, "ripe"),
    "avocado": Food("avocado|avokado", (3, 4), 250, "ripe"),
    "watermelon": Food("watermelon|karpuz", (3, 4), 495),
    "pomegranate": Food("pomegranate|nar", (30, 90), 269),
    "olive": Food("olive|zeytin", (14, 14), 187, "open olives"),
    "egg": Food("egg|yumurta", (21, 35), 21, "in the shell", True),
    "cheese": Food("cheese|peynir|kasar|cheddar", (7, 14), 7, "soft cheese; hard cheese keeps longer", True),
    "bread": Food("bread|ekmek", (14, 21), 195, "packaged bread"),
    "yogurt": Food("yogurt|yoghurt", (7, 14), 33, "", True),
    "butter": Food("butter|tereyagi", (30, 60), 1),
    "milk": Food("milk|sut", None, 27, "", True),
    "fish": Food("fish|balik|sea bass|levrek|cipura|hamsi", (1, 2), 144, "raw", True),
    "chicken": Food("chicken|tavuk|pilic", (1, 2), 113, "raw", True),
    "meat": Food("meat|beef|steak|et|biftek", (3, 5), 40, "raw pieces; ground meat 1 to 2 days", True),
}
GROUND_MEAT = Food("ground|minced?|kiyma", (1, 2), 43, "raw ground meat", True)
ENDINGS = "(s|es|ler|lar|i|u|si)?"
# These names hold a food word but are something else.
OTHER = re.compile(
    r"\b(sweet potato|tatli patates|spring onion|green onion|(taze|yesil) sogan|black pepper|(pul|kara) biber|olive oil"
    r"|zeytin ?yagi|peanut butter|(kuru|dried|baked|kidney|black|coffee) (fasulye|beans?)|yer elmasi)")
PATTERNS = {key: re.compile(rf"\b({food.names}){ENDINGS}\b") for key, food in FOODS.items()}
GROUND = re.compile(rf"\b({GROUND_MEAT.names})\b")


def plain(text: str) -> str:
    """Turkish lower case without accents: "ŞEFTALİ" and "seftali" are the same."""
    lower = text.replace("I", "ı").replace("İ", "i").lower()
    letters = unicodedata.normalize("NFD", lower)
    return "".join(c for c in letters if not unicodedata.combining(c)).replace("ı", "i")


def find_food(name: str) -> Food | None:
    text = plain(name)
    if OTHER.search(text):
        return None
    if GROUND.search(text):
        return GROUND_MEAT
    return next((FOODS[key] for key, pattern in PATTERNS.items() if pattern.search(text)), None)
