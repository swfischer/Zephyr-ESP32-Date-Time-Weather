/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Weather API fetching, JSON parsing, forecast condensation, and moon calculations.
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/socket.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "settings.h"
#include "app_settings.h"
#include "external.h"
#include "weather.h"

LOG_MODULE_REGISTER(weather, LOG_LEVEL_INF);

static const char *const WEEKDAYS_LOG_ABBR[] = {
	"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"
};

static struct current_weather_data g_current = {
	.valid = false,
	.timezone_offset = DEFAULT_TZ_OFFSET_SEC,
};

static struct day_forecast g_forecasts[MAX_FORECASTS];

const struct current_weather_data *weather_get_current(void)
{
	return &g_current;
}

const struct day_forecast *weather_get_forecasts(void)
{
	return g_forecasts;
}

void weather_get_local_tm(int64_t utc_sec, struct tm *out_tm)
{
	time_t local_sec = (time_t)(utc_sec + g_current.timezone_offset);

	gmtime_r(&local_sec, out_tm);
}

/* --------------------------------------------------------------------------
 * Lightweight JSON Extraction Helpers
 * -------------------------------------------------------------------------- */

static const char *json_find_key_in_range(const char *start, const char *end, const char *key)
{
	char pattern[40];
	int pat_len = snprintf(pattern, sizeof(pattern), "\"%s\"", key);

	if (pat_len <= 0 || pat_len >= (int)sizeof(pattern)) {
		return NULL;
	}

	const char *p = start;

	while (p && p + pat_len < end) {
		const char *match = strstr(p, pattern);

		if (!match || match >= end) {
			return NULL;
		}
		const char *colon = match + pat_len;

		while (colon < end && (*colon == ' ' || *colon == '\t')) {
			colon++;
		}
		if (colon < end && *colon == ':') {
			colon++;
			while (colon < end && (*colon == ' ' || *colon == '\t')) {
				colon++;
			}
			return colon;
		}
		p = match + pat_len;
	}
	return NULL;
}

static bool json_get_float_range(const char *start, const char *end,
				 const char *key, float *out_val)
{
	const char *val = json_find_key_in_range(start, end, key);

	if (!val) {
		return false;
	}
	*out_val = strtof(val, NULL);
	return true;
}

static bool json_get_int64_range(const char *start, const char *end,
				 const char *key, int64_t *out_val)
{
	const char *val = json_find_key_in_range(start, end, key);

	if (!val) {
		return false;
	}
	*out_val = strtoll(val, NULL, 10);
	return true;
}

static bool json_get_string_range(const char *start, const char *end,
				  const char *key, char *out_buf, size_t out_len)
{
	const char *val = json_find_key_in_range(start, end, key);

	if (!val || val >= end || *val != '"') {
		return false;
	}
	val++; /* skip opening quote */

	size_t i = 0;

	while (val < end && *val != '"' && *val != '\0' && i + 1 < out_len) {
		out_buf[i++] = *val++;
	}
	out_buf[i] = '\0';
	return true;
}

/* --------------------------------------------------------------------------
 * OpenWeatherMap Current Weather & 4-Day Forecast
 * -------------------------------------------------------------------------- */

int weather_fetch_current(void)
{
	char path[192];

	const struct weather_location *loc = app_settings_get_location();

	snprintf(path, sizeof(path),
		 "/data/2.5/weather?id=%s&appid=%s&units=imperial&lang=%s",
		 loc->id,
		 OPEN_WEATHER_MAP_API_KEY,
		 OPEN_WEATHER_MAP_LANGUAGE);

	int sock = external_http_get_socket(OPEN_WEATHER_MAP_HOST,
					    OPEN_WEATHER_MAP_PORT, path);
	if (sock < 0) {
		return sock;
	}

	static char rx_buf[2048];
	int total = 0;

	while (total < (int)sizeof(rx_buf) - 1) {
		int r = zsock_recv(sock, rx_buf + total, sizeof(rx_buf) - 1 - total, 0);

		if (r <= 0) {
			break;
		}
		total += r;
	}
	rx_buf[total] = '\0';
	zsock_close(sock);

	const char *body = strstr(rx_buf, "\r\n\r\n");

	if (!body) {
		LOG_ERR("Invalid HTTP response for current weather");
		return -EBADMSG;
	}
	body += 4;
	const char *end = rx_buf + total;

	/* Parse weather[0] */
	const char *weather_arr = strstr(body, "\"weather\"");

	if (weather_arr) {
		int64_t wid = 0;

		if (json_get_int64_range(weather_arr, end, "id", &wid)) {
			g_current.weather_id = (uint16_t)wid;
		}
		json_get_string_range(weather_arr, end, "main",
				      g_current.main_cond, sizeof(g_current.main_cond));
		json_get_string_range(weather_arr, end, "description",
				      g_current.description, sizeof(g_current.description));
	}

	/* Parse main.{temp, pressure, humidity} */
	const char *main_obj = strstr(body, "\"main\"");

	if (main_obj) {
		int64_t val = 0;

		json_get_float_range(main_obj, end, "temp", &g_current.temp_f);
		if (json_get_int64_range(main_obj, end, "pressure", &val)) {
			g_current.pressure = (uint16_t)val;
		}
		if (json_get_int64_range(main_obj, end, "humidity", &val)) {
			g_current.humidity = (uint8_t)val;
		}
	}

	/* Parse wind.{speed, deg} */
	const char *wind_obj = strstr(body, "\"wind\"");

	if (wind_obj) {
		json_get_float_range(wind_obj, end, "speed", &g_current.wind_mph);
		json_get_float_range(wind_obj, end, "deg", &g_current.wind_deg);
	}

	/* Parse sys.{sunrise, sunset} */
	const char *sys_obj = strstr(body, "\"sys\"");

	if (sys_obj) {
		json_get_int64_range(sys_obj, end, "sunrise", &g_current.sunrise);
		json_get_int64_range(sys_obj, end, "sunset", &g_current.sunset);
	}

	/* Parse dt, timezone, name */
	json_get_int64_range(body, end, "dt", &g_current.observation_time);

	int64_t tz_off = 0;

	if (json_get_int64_range(body, end, "timezone", &tz_off)) {
		g_current.timezone_offset = (int32_t)tz_off;
	}

	if (!json_get_string_range(body, end, "name",
				   g_current.city_name, sizeof(g_current.city_name)) ||
	    g_current.city_name[0] == '\0') {
		strncpy(g_current.city_name, app_settings_get_location()->name,
			sizeof(g_current.city_name) - 1);
	}

	g_current.valid = true;
	LOG_INF("Current weather updated: %s, %.1f F, %u%% RH, %u hPa, wind %.1f mph",
		g_current.description, (double)g_current.temp_f,
		g_current.humidity, g_current.pressure, (double)g_current.wind_mph);

	return 0;
}

static void process_forecast_slot(int64_t slot_dt, float temp_f,
				  uint16_t cond_id, const char *main_cond,
				  const char *desc, int today_wday)
{
	struct tm slot_tm;

	weather_get_local_tm(slot_dt, &slot_tm);

	if (slot_tm.tm_wday == today_wday) {
		return;
	}

	int idx = -1;

	for (int i = 0; i < MAX_FORECASTS; i++) {
		if (g_forecasts[i].valid && g_forecasts[i].wday == slot_tm.tm_wday) {
			idx = i;
			break;
		}
		if (!g_forecasts[i].valid) {
			idx = i;
			g_forecasts[i].valid = true;
			g_forecasts[i].wday = slot_tm.tm_wday;
			g_forecasts[i].min_temp_f = temp_f;
			g_forecasts[i].max_temp_f = temp_f;
			g_forecasts[i].best_noon_diff = 99;
			break;
		}
	}

	if (idx < 0) {
		return;
	}

	if (temp_f < g_forecasts[idx].min_temp_f) {
		g_forecasts[idx].min_temp_f = temp_f;
	}
	if (temp_f > g_forecasts[idx].max_temp_f) {
		g_forecasts[idx].max_temp_f = temp_f;
	}

	int noon_diff = slot_tm.tm_hour - 12;

	if (noon_diff < 0) {
		noon_diff = -noon_diff;
	}
	if (noon_diff < g_forecasts[idx].best_noon_diff) {
		g_forecasts[idx].best_noon_diff = noon_diff;
		g_forecasts[idx].condition_id = cond_id;
		strncpy(g_forecasts[idx].main_cond, main_cond,
			sizeof(g_forecasts[idx].main_cond) - 1);
		g_forecasts[idx].main_cond[sizeof(g_forecasts[idx].main_cond) - 1] = '\0';

		strncpy(g_forecasts[idx].description, desc,
			sizeof(g_forecasts[idx].description) - 1);
		g_forecasts[idx].description[sizeof(g_forecasts[idx].description) - 1] = '\0';
	}
}

int weather_fetch_forecast(void)
{
	char path[192];

	const struct weather_location *loc = app_settings_get_location();

	snprintf(path, sizeof(path),
		 "/data/2.5/forecast?id=%s&appid=%s&units=imperial&lang=%s",
		 loc->id,
		 OPEN_WEATHER_MAP_API_KEY,
		 OPEN_WEATHER_MAP_LANGUAGE);

	int sock = external_http_get_socket(OPEN_WEATHER_MAP_HOST,
					    OPEN_WEATHER_MAP_PORT, path);
	if (sock < 0) {
		return sock;
	}

	memset(g_forecasts, 0, sizeof(g_forecasts));

	time_t now_utc = time(NULL);
	struct tm today_tm;

	weather_get_local_tm((int64_t)now_utc, &today_tm);
	int today_wday = today_tm.tm_wday;

	/* Stream-parse the ~15 KB forecast response using a 2.5 KB sliding buffer */
	static char stream_buf[2560];
	int buf_len = 0;
	bool headers_skipped = false;

	while (1) {
		int r = zsock_recv(sock, stream_buf + buf_len,
				   sizeof(stream_buf) - 1 - buf_len, 0);
		if (r <= 0) {
			break;
		}
		buf_len += r;
		stream_buf[buf_len] = '\0';

		char *parse_pos = stream_buf;

		if (!headers_skipped) {
			char *body = strstr(stream_buf, "\r\n\r\n");

			if (!body) {
				if (buf_len >= (int)sizeof(stream_buf) - 1) {
					buf_len = 0;
				}
				continue;
			}
			parse_pos = body + 4;
			headers_skipped = true;
		}

		while (1) {
			char *item_start = strstr(parse_pos, "{\"dt\":");

			if (!item_start) {
				break;
			}

			char *next_item = strstr(item_start + 6, "{\"dt\":");

			if (!next_item) {
				next_item = strstr(item_start + 6, "\"city\":");
			}
			if (!next_item) {
				parse_pos = item_start;
				break;
			}

			int64_t slot_dt = 0;
			float temp_f = 0.0f;
			int64_t cond_id = 800;
			char main_cond[20] = "Clear";
			char desc[32] = "";

			if (json_get_int64_range(item_start, next_item, "dt", &slot_dt) &&
			    json_get_float_range(item_start, next_item, "temp", &temp_f)) {
				const char *w_pos = json_find_key_in_range(
					item_start, next_item, "weather");
				if (w_pos) {
					json_get_int64_range(w_pos, next_item, "id", &cond_id);
					json_get_string_range(w_pos, next_item, "main",
							      main_cond, sizeof(main_cond));
					json_get_string_range(w_pos, next_item, "description",
							      desc, sizeof(desc));
				}
				process_forecast_slot(slot_dt, temp_f, (uint16_t)cond_id,
						      main_cond, desc, today_wday);
			}

			parse_pos = next_item;
		}

		int remaining = (stream_buf + buf_len) - parse_pos;

		if (remaining > 0 && parse_pos > stream_buf) {
			memmove(stream_buf, parse_pos, remaining);
			buf_len = remaining;
		} else if (remaining <= 0) {
			buf_len = 0;
		} else if (buf_len >= (int)sizeof(stream_buf) - 1) {
			memmove(stream_buf, stream_buf + 1024, buf_len - 1024);
			buf_len -= 1024;
		}
	}

	zsock_close(sock);

	int valid_days = 0;

	for (int i = 0; i < MAX_FORECASTS; i++) {
		if (g_forecasts[i].valid) {
			valid_days++;
			LOG_INF("Forecast[%d]: %s %.0f..%.0f F (%s)",
				i, WEEKDAYS_LOG_ABBR[g_forecasts[i].wday % 7],
				(double)g_forecasts[i].min_temp_f,
				(double)g_forecasts[i].max_temp_f,
				g_forecasts[i].main_cond);
		}
	}

	return (valid_days > 0) ? 0 : -ENODATA;
}
