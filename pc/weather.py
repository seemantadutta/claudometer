"""The weather for the place that the user chose, from Open-Meteo.com.

No account or key is needed. Nothing is asked before the user chooses a place. After
that, Open-Meteo gets the position of that place, rounded to about 10 km.
"""

import json
import threading
import time
import urllib.parse
import urllib.request

FORECAST_URL = "https://api.open-meteo.com/v1/forecast"
SEARCH_URL = "https://geocoding-api.open-meteo.com/v1/search"
POLL_SECONDS = 15 * 60
RETRY_SECONDS = 60
NEW_MOON = 947182440                     # 6 January 2000, 18:14 UTC
MOON_SECONDS = 29.530588853 * 24 * 3600  # from one new moon to the next
FAHRENHEIT_COUNTRIES = {"US", "PR", "GU", "VI"}
OLD_SECONDS = 60 * 60                    # after this, no weather is better than old weather


def ask(url, **values):
    address = f"{url}?{urllib.parse.urlencode(values)}"
    with urllib.request.urlopen(address, timeout=15) as answer:
        return json.load(answer)


def find_places(name):
    """Places with this name or postcode, as {"name", "latitude", "longitude", "fahrenheit"}."""
    places = []
    for found in ask(SEARCH_URL, name=name, count=10).get("results", []):
        words = [found["name"], found.get("admin1"), found.get("country")]
        places.append({"name": ", ".join(word for word in words if word),
                       "latitude": round(found["latitude"], 1),
                       "longitude": round(found["longitude"], 1),
                       "fahrenheit": found.get("country_code") in FAHRENHEIT_COUNTRIES})
    return places


def weather_name(code):
    """The board's name for a WMO weather code. Fog counts as overcast, and storms as rain."""
    if code <= 1:
        return "sunny"
    if code == 2:
        return "partly"
    if code < 50:
        return "overcast"
    if 71 <= code <= 77 or code in (85, 86):
        return "snow"
    return "rain"


def moon_phase(now, latitude):
    """0 is a new moon, 2 the first quarter, 4 full and 6 the last quarter."""
    phase = round((now - NEW_MOON) / MOON_SECONDS * 8) % 8
    # South of the equator the other side is lit.
    return phase if latitude >= 0 else -phase % 8


def current_weather(place):
    """What the board needs: the weather, the temperature and the moon, such as
    ("rain", "50F", -1). The moon is -1 by day."""
    unit = "fahrenheit" if place.get("fahrenheit") else "celsius"
    now = ask(FORECAST_URL, latitude=place["latitude"], longitude=place["longitude"],
              current="weather_code,temperature_2m,is_day", temperature_unit=unit)["current"]
    return (weather_name(now["weather_code"]),
            f"{round(now['temperature_2m'])}{unit[0].upper()}",
            -1 if now["is_day"] else moon_phase(time.time(), place["latitude"]))


class WeatherReader(threading.Thread):
    def __init__(self, state, log):
        super().__init__(daemon=True)
        self.state = state
        self.log = log

    def run(self):
        good_at = None
        problem = None
        place = None
        while True:
            self.state.weather_wanted.clear()
            if place != self.state.place:
                place = self.state.place
                good_at = None
            wait = POLL_SECONDS
            if place and self.state.show_weather:
                try:
                    self.show(place, *current_weather(place))
                    good_at, problem = time.monotonic(), None
                except Exception as error:
                    wait = RETRY_SECONDS
                    if str(error) != problem:
                        problem = str(error)
                        self.log(f"The weather is not available: {problem}")
                    if good_at is None or time.monotonic() - good_at > OLD_SECONDS:
                        self.show(place, "none", "", -1)
            else:
                self.show(place, "none", "", -1)
            self.state.weather_wanted.wait(wait)

    def show(self, place, weather, temperature, moon):
        # The user can choose another place while the answer is on its way.
        if place == self.state.place:
            self.state.change(save=False, weather=weather, temperature=temperature, moon=moon)
