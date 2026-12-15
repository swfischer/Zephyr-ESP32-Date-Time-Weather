/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Configuration settings replicated from thingpulse-esp32-weather/src/settings.h
 */

#ifndef SETTINGS_H_
#define SETTINGS_H_

#include <stdbool.h>

/* Wi-Fi Credentials */
#define WIFI_SSID                       "<<fill-in-SSID>>"
#define WIFI_PASSWORD                   "<<fill-in-password>>"

/* Time / SNTP Configuration */
#define NTP_SERVER                      "pool.ntp.org"
#define DEFAULT_TZ_OFFSET_SEC           (-6 * 3600) /* CST default; updated from OWM timezone */

/* Weather Update Interval */
#define UPDATE_INTERVAL_MINUTES         10

/* Default Unit System (false = Imperial °F/mph, true = Metric °C/m/s) */
#define DEFAULT_IS_METRIC               false

/* OpenWeatherMap API Configuration */
#define OPEN_WEATHER_MAP_HOST           "api.openweathermap.org"
#define OPEN_WEATHER_MAP_PORT           "80"
#define OPEN_WEATHER_MAP_API_KEY        "<<fill-in-open-weather-map-api-key>>"
#define OPEN_WEATHER_MAP_LANGUAGE       "en"
#define MAX_FORECASTS                   4

struct weather_location {
	const char *id;
	const char *name;
};

static const struct weather_location WEATHER_LOCATIONS[] = {
	// <<fill-in-any-desired-locations>>
	{ "4887398", "Chicago" },
	{ "4174757", "Tampa" },
	{ "6545270", "Paris, France" },
};

#define WEATHER_LOCATIONS_COUNT (sizeof(WEATHER_LOCATIONS) / sizeof(WEATHER_LOCATIONS[0]))
#define DEFAULT_LOCATION_IDX    0U

/* Display Geometry & Palette */
#define SCREEN_WIDTH                    320
#define SCREEN_HEIGHT                   480
#define COLOR_TP_BLUE_HEX               0x309B00
#define COLOR_DIVIDER_GREY_HEX          0x848484
#define COLOR_CARD_BG_HEX               0x141E28

#define APP_VERSION                     "0.7.0"

#endif /* SETTINGS_H_ */
