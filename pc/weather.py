"""The weather for the place that the user chose, from Open-Meteo.com.

No account or key is needed. Nothing is asked before the user chooses a place. After
that, Open-Meteo gets the position of that place, rounded to about 10 km. For a place in
the United States, the National Weather Service gets it too, for its tornado and flood
alerts.
"""

import json
import threading
import time
import urllib.parse
import urllib.request

FORECAST_URL = "https://api.open-meteo.com/v1/forecast"
SEARCH_URL = "https://geocoding-api.open-meteo.com/v1/search"
ALERTS_URL = "https://api.weather.gov/alerts/active"
POLL_SECONDS = 15 * 60
ALERT_POLL_SECONDS = 2 * 60              # a tornado warning can be short
RETRY_SECONDS = 60
NEW_MOON = 947182440                     # 6 January 2000, 18:14 UTC
MOON_SECONDS = 29.530588853 * 24 * 3600  # from one new moon to the next
FAHRENHEIT_COUNTRIES = {"US", "PR", "GU", "VI"}
WINDY_KMH = 30                           # a wind that moves small trees
WINDY_GUST_KMH = 50
OLD_SECONDS = 60 * 60                    # after this, no weather is better than old weather


def ask(url, **values):
    address = f"{url}?{urllib.parse.urlencode(values)}"
    # The National Weather Service refuses programs without a name.
    request = urllib.request.Request(address, headers={"User-Agent": "desk-weather-display"})
    with urllib.request.urlopen(request, timeout=15) as answer:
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
    """What the board needs: the weather, the temperature, the moon and whether it
    is windy, such as ("rain", "50F", -1, True). The moon is -1 by day."""
    unit = "fahrenheit" if place.get("fahrenheit") else "celsius"
    now = ask(FORECAST_URL, latitude=place["latitude"], longitude=place["longitude"],
              current="weather_code,temperature_2m,is_day,wind_speed_10m,wind_gusts_10m",
              temperature_unit=unit, wind_speed_unit="kmh")["current"]
    windy = ((now.get("wind_speed_10m") or 0) >= WINDY_KMH
             or (now.get("wind_gusts_10m") or 0) >= WINDY_GUST_KMH)
    return (weather_name(now["weather_code"]),
            f"{round(now['temperature_2m'])}{unit[0].upper()}",
            -1 if now["is_day"] else moon_phase(time.time(), place["latitude"]),
            windy)


def alert_name(events):
    """The board's name for the most urgent of these alerts, such as "Flash Flood Warning"."""
    for name in ("tornado_warning", "flood_warning", "tornado_watch", "flood_watch"):
        danger, level = name.split("_")
        if any(danger in event.lower() and event.lower().endswith(level) for event in events):
            return name
    return "none"


def current_alert(place):
    if not place.get("fahrenheit"):          # only the United States has this service
        return "none"
    found = ask(ALERTS_URL, status="actual", point=f"{place['latitude']},{place['longitude']}")
    return alert_name([alert["properties"]["event"] for alert in found["features"]])


class AlertReader(threading.Thread):
    """Apart from the weather, because an alert must show sooner."""

    def __init__(self, state, log):
        super().__init__(daemon=True)
        self.state = state
        self.log = log

    def run(self):
        good_at = problem = place = None
        while True:
            self.state.alerts_wanted.clear()
            if place != self.state.place:
                place, good_at = self.state.place, None
            alert = "none"
            if place and self.state.show_weather:
                try:
                    alert = current_alert(place)
                    good_at, problem = time.monotonic(), None
                except Exception as error:
                    if str(error) != problem:
                        problem = str(error)
                        self.log(f"The weather alerts are not available: {problem}")
                    if good_at is not None and time.monotonic() - good_at < OLD_SECONDS:
                        alert = self.state.alert         # still the best answer
            if place == self.state.place and alert != self.state.alert:
                self.state.change(save=False, alert=alert)
                self.log(f"Weather alert: {alert}")
            self.state.alerts_wanted.wait(ALERT_POLL_SECONDS)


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
                        self.show(place, "none", "", -1, False)
            else:
                self.show(place, "none", "", -1, False)
            self.state.weather_wanted.wait(wait)

    def show(self, place, weather, temperature, moon, windy):
        # The user can choose another place while the answer is on its way.
        if place == self.state.place:
            self.state.change(save=False, weather=weather, temperature=temperature,
                              moon=moon, windy=windy)
