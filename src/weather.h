/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Weather API fetching, JSON parsing, and forecast condensation.
 */

#ifndef DATE_TIME_WEATHER_WEATHER_H_
#define DATE_TIME_WEATHER_WEATHER_H_

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "settings.h"

struct current_weather_data {
	bool valid;
	float temp_f;
	uint8_t humidity;
	uint16_t pressure;
	float wind_mph;
	float wind_deg;
	uint16_t weather_id;
	char main_cond[24];
	char description[48];
	char city_name[32];
	int64_t observation_time;
	int64_t sunrise;
	int64_t sunset;
	int32_t timezone_offset;
};

struct day_forecast {
	bool valid;
	int wday;
	float min_temp_f;
	float max_temp_f;
	int best_noon_diff;
	uint16_t condition_id;
	char main_cond[20];
	char description[32];
};

/**
 * @brief Fetch current weather conditions from OpenWeatherMap and update state.
 *
 * @return 0 on success, negative errno on failure.
 */
int weather_fetch_current(void);

/**
 * @brief Fetch 5-day / 3-hour forecast from OpenWeatherMap and condense into 4 days.
 *
 * @return 0 on success, negative errno on failure.
 */
int weather_fetch_forecast(void);

/**
 * @brief Get a pointer to the current weather data state.
 */
const struct current_weather_data *weather_get_current(void);

/**
 * @brief Get a pointer to the 4-day forecast array (length MAX_FORECASTS).
 */
const struct day_forecast *weather_get_forecasts(void);

/**
 * @brief Convert a UTC epoch timestamp to local broken-down time using the current timezone.
 */
void weather_get_local_tm(int64_t utc_sec, struct tm *out_tm);

#endif /* DATE_TIME_WEATHER_WEATHER_H_ */
