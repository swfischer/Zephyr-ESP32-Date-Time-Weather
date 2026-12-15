/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * LVGL GUI construction, screen transitions, and touch handling implementation.
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <lvgl.h>
#include <stdio.h>
#include <time.h>

#include "settings.h"
#include "app_settings.h"
#include "weather.h"
#include "weather_icons.h"
#include "gear_icon.h"
#include "gui.h"

LOG_MODULE_REGISTER(gui, LOG_LEVEL_INF);

static const char *const WEEKDAYS_FULL[] = {
	"Sunday", "Monday", "Tuesday", "Wednesday",
	"Thursday", "Friday", "Saturday"
};

static const char *const WEEKDAYS_ABBR[] = {
	"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"
};

static const char *const WIND_DIRECTIONS[] = {
	"N", "NE", "E", "SE", "S", "SW", "W", "NW"
};

/* GUI State */
static bool g_force_refresh;

/* LVGL Objects */
static lv_obj_t *scr_progress;
static lv_obj_t *lbl_prog_status;
static lv_obj_t *bar_progress;

static lv_obj_t *scr_main;
static lv_obj_t *scr_settings;
static lv_obj_t *sw_time_24h;
static lv_obj_t *sw_temp_c;
static lv_obj_t *sw_wind_ms;
static lv_obj_t *loc_btns[WEATHER_LOCATIONS_COUNT];
static uint8_t g_pending_loc_idx;
static lv_obj_t *lbl_weekday;
static lv_obj_t *lbl_time;
static lv_obj_t *lbl_ampm;
static lv_obj_t *lbl_date;

static lv_obj_t *lbl_location;
static lv_obj_t *lbl_weather_desc;
static lv_obj_t *img_current_weather;
static lv_obj_t *lbl_current_temp;
static lv_obj_t *lbl_humidity_val;
static lv_obj_t *lbl_pressure_val;
static lv_obj_t *lbl_wind_dir;
static lv_obj_t *lbl_wind_speed;
static lv_obj_t *lbl_sunrise;
static lv_obj_t *lbl_sunset;

static lv_obj_t *lbl_fc_day[MAX_FORECASTS];
static lv_obj_t *lbl_fc_temp[MAX_FORECASTS];
static lv_obj_t *img_fc_cond[MAX_FORECASTS];

static lv_point_precise_t line_pts_1[] = { {10, 156}, {310, 156} };
static lv_point_precise_t line_pts_2[] = { {10, 350}, {310, 350} };
static lv_point_precise_t line_pts_settings[] = { {10, 54}, {310, 54} };

/* Unit Conversion Helpers */
static float f_to_c(float temp_f)
{
	return (temp_f - 32.0f) * 5.0f / 9.0f;
}

static float mph_to_ms(float mph)
{
	return mph * 0.44704f;
}

static float disp_temp(float temp_f)
{
	return app_settings_get()->is_celsius ? f_to_c(temp_f) : temp_f;
}

static float disp_wind(float mph)
{
	return app_settings_get()->is_ms ? mph_to_ms(mph) : mph;
}

void gui_pump_ms(int32_t duration_ms)
{
	int64_t end = k_uptime_get() + duration_ms;

	do {
		lv_timer_handler();
		k_msleep(20);
	} while (k_uptime_get() < end);
}

bool gui_take_force_refresh(void)
{
	if (g_force_refresh) {
		g_force_refresh = false;
		return true;
	}
	return false;
}

static void format_sun_time(int64_t utc_ts, char *buf, size_t len)
{
	if (utc_ts <= 0) {
		snprintf(buf, len, "--:--");
		return;
	}

	struct tm tm_val;

	weather_get_local_tm(utc_ts, &tm_val);
	if (!app_settings_get()->is_24h) {
		int hr12 = tm_val.tm_hour % 12;

		if (hr12 == 0) {
			hr12 = 12;
		}
		snprintf(buf, len, "%02d:%02d%s",
			 hr12, tm_val.tm_min, (tm_val.tm_hour >= 12) ? "p" : "a");
	} else {
		snprintf(buf, len, "%02d:%02d", tm_val.tm_hour, tm_val.tm_min);
	}
}

void gui_update_time(void)
{
	time_t now_utc = time(NULL);
	struct tm local_tm;

	weather_get_local_tm((int64_t)now_utc, &local_tm);

	/* 1. Day of the week on its own line in large text */
	const char *wday_name = WEEKDAYS_FULL[local_tm.tm_wday % 7];

	lv_label_set_text(lbl_weekday, wday_name);

	/* 2. Time info below the day of the week */
	const struct app_settings *cfg = app_settings_get();
	char time_buf[24];

	if (!cfg->is_24h) {
		int hr12 = local_tm.tm_hour % 12;

		if (hr12 == 0) {
			hr12 = 12;
		}
		snprintf(time_buf, sizeof(time_buf), "%02d:%02d:%02d",
			 hr12, local_tm.tm_min, local_tm.tm_sec);
		lv_label_set_text(lbl_time, time_buf);
		lv_label_set_text(lbl_ampm, (local_tm.tm_hour >= 12) ? "pm" : "am");
	} else {
		snprintf(time_buf, sizeof(time_buf), "%02d:%02d:%02d",
			 local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec);
		lv_label_set_text(lbl_time, time_buf);
		lv_label_set_text(lbl_ampm, "");
	}

	/* 3. Date below the time in large text */
	char date_buf[32];

	if (!cfg->is_24h) {
		snprintf(date_buf, sizeof(date_buf), "%02d/%02d/%04d",
			 local_tm.tm_mon + 1,
			 local_tm.tm_mday,
			 local_tm.tm_year + 1900);
	} else {
		snprintf(date_buf, sizeof(date_buf), "%02d.%02d.%04d",
			 local_tm.tm_mday,
			 local_tm.tm_mon + 1,
			 local_tm.tm_year + 1900);
	}
	lv_label_set_text(lbl_date, date_buf);
}

void gui_update_weather(void)
{
	char buf[64];
	const struct current_weather_data *cur = weather_get_current();
	const struct day_forecast *forecasts = weather_get_forecasts();

	lv_label_set_text(lbl_location, app_settings_get_location()->name);

	if (cur->valid) {
		bool is_night = (cur->sunrise > 0 && cur->sunset > 0) &&
				(cur->observation_time < cur->sunrise ||
				 cur->observation_time > cur->sunset);

		lv_label_set_text(lbl_weather_desc, cur->description);
		lv_image_set_src(img_current_weather,
				 weather_icon_get(cur->weather_id, is_night));

		const struct app_settings *cfg = app_settings_get();

		snprintf(buf, sizeof(buf), "%.1f\xC2\xB0%s",
			 (double)disp_temp(cur->temp_f),
			 cfg->is_celsius ? "C" : "F");
		lv_label_set_text(lbl_current_temp, buf);

		snprintf(buf, sizeof(buf), "%u%%", cur->humidity);
		lv_label_set_text(lbl_humidity_val, buf);

		snprintf(buf, sizeof(buf), "%u hPa", cur->pressure);
		lv_label_set_text(lbl_pressure_val, buf);

		int wind_idx = ((int)((cur->wind_deg + 22.5f) / 45.0f)) % 8;

		if (wind_idx < 0) {
			wind_idx += 8;
		}
		snprintf(buf, sizeof(buf), "%s %.0f\xC2\xB0",
			 WIND_DIRECTIONS[wind_idx], (double)cur->wind_deg);
		lv_label_set_text(lbl_wind_dir, buf);

		snprintf(buf, sizeof(buf), "%.0f %s",
			 (double)disp_wind(cur->wind_mph),
			 cfg->is_ms ? "m/s" : "mph");
		lv_label_set_text(lbl_wind_speed, buf);
	}

	/* Sunrise / Sunset inside Current Weather Section */
	char rise_str[16];
	char set_str[16];

	format_sun_time(cur->sunrise, rise_str, sizeof(rise_str));
	format_sun_time(cur->sunset, set_str, sizeof(set_str));

	snprintf(buf, sizeof(buf), "R: %s", rise_str);
	lv_label_set_text(lbl_sunrise, buf);

	snprintf(buf, sizeof(buf), "S: %s", set_str);
	lv_label_set_text(lbl_sunset, buf);

	/* 4-Day Forecast Columns at Bottom */
	for (int i = 0; i < MAX_FORECASTS; i++) {
		if (forecasts[i].valid) {
			lv_label_set_text(lbl_fc_day[i],
					  WEEKDAYS_ABBR[forecasts[i].wday % 7]);

			snprintf(buf, sizeof(buf), "%.0f-%.0f\xC2\xB0",
				 (double)disp_temp(forecasts[i].min_temp_f),
				 (double)disp_temp(forecasts[i].max_temp_f));
			lv_label_set_text(lbl_fc_temp[i], buf);

			lv_image_set_src(img_fc_cond[i],
					 weather_icon_get(forecasts[i].condition_id, false));
		} else {
			lv_label_set_text(lbl_fc_day[i], "---");
			lv_label_set_text(lbl_fc_temp[i], "--\xC2\xB0");
			lv_image_set_src(img_fc_cond[i], &weather_icon_n_a);
		}
	}
}

void gui_show_progress(const char *text, int32_t percent)
{
	if (lv_screen_active() != scr_progress) {
		lv_screen_load(scr_progress);
	}
	lv_label_set_text(lbl_prog_status, text);
	lv_bar_set_value(bar_progress, percent, LV_ANIM_OFF);
	lv_timer_handler();
}

void gui_show_main_screen(void)
{
	lv_screen_load(scr_main);
	lv_timer_handler();
}

static void sync_switch_state(lv_obj_t *sw, bool checked)
{
	if (checked) {
		lv_obj_add_state(sw, LV_STATE_CHECKED);
	} else {
		lv_obj_remove_state(sw, LV_STATE_CHECKED);
	}
}

static void update_location_list_ui(uint8_t selected_idx)
{
	for (uint8_t i = 0; i < (uint8_t)WEATHER_LOCATIONS_COUNT; i++) {
		bool sel = (i == selected_idx);

		lv_obj_set_style_bg_color(loc_btns[i],
					  sel ? lv_color_hex(COLOR_TP_BLUE_HEX)
					      : lv_color_hex(COLOR_CARD_BG_HEX),
					  0);
	}
}

static void loc_btn_cb(lv_event_t *e)
{
	if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
		return;
	}

	uint8_t idx = (uint8_t)(uintptr_t)lv_event_get_user_data(e);

	if (idx < WEATHER_LOCATIONS_COUNT) {
		g_pending_loc_idx = idx;
		update_location_list_ui(idx);
	}
}

static void settings_btn_cb(lv_event_t *e)
{
	if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
		return;
	}

	const struct app_settings *cfg = app_settings_get();

	sync_switch_state(sw_time_24h, cfg->is_24h);
	sync_switch_state(sw_temp_c, cfg->is_celsius);
	sync_switch_state(sw_wind_ms, cfg->is_ms);

	g_pending_loc_idx = cfg->location_idx;
	if (g_pending_loc_idx >= WEATHER_LOCATIONS_COUNT) {
		g_pending_loc_idx = DEFAULT_LOCATION_IDX;
	}
	update_location_list_ui(g_pending_loc_idx);
	lv_obj_scroll_to_view(loc_btns[g_pending_loc_idx], LV_ANIM_OFF);

	lv_screen_load(scr_settings);
}

static void settings_ok_cb(lv_event_t *e)
{
	if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
		return;
	}

	bool loc_changed = (g_pending_loc_idx != app_settings_get()->location_idx);

	struct app_settings cfg = {
		.is_24h = lv_obj_has_state(sw_time_24h, LV_STATE_CHECKED),
		.is_celsius = lv_obj_has_state(sw_temp_c, LV_STATE_CHECKED),
		.is_ms = lv_obj_has_state(sw_wind_ms, LV_STATE_CHECKED),
		.location_idx = g_pending_loc_idx,
	};

	app_settings_save(&cfg);
	gui_update_time();
	gui_update_weather();
	if (loc_changed) {
		g_force_refresh = true;
	}
	lv_screen_load(scr_main);
}

static void build_progress_screen(void)
{
	scr_progress = lv_obj_create(NULL);
	lv_obj_set_style_bg_color(scr_progress, lv_color_black(), 0);
	lv_obj_set_style_bg_opa(scr_progress, LV_OPA_COVER, 0);

	lv_obj_t *lbl_title1 = lv_label_create(scr_progress);
	lv_label_set_text(lbl_title1, "Date/Time/Weather Station");
	lv_obj_set_style_text_color(lbl_title1, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_title1, &lv_font_montserrat_20, 0);
	lv_obj_align(lbl_title1, LV_ALIGN_TOP_MID, 0, 65);

	lv_obj_t *lbl_title2 = lv_label_create(scr_progress);
	lv_label_set_text(lbl_title2, "(Zephyr RTOS Based)");
	lv_obj_set_style_text_color(lbl_title2, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_title2, &lv_font_montserrat_18, 0);
	lv_obj_align(lbl_title2, LV_ALIGN_TOP_MID, 0, 95);

	lv_obj_t *lbl_ver = lv_label_create(scr_progress);
	lv_label_set_text(lbl_ver, "v" APP_VERSION);
	lv_obj_set_style_text_color(lbl_ver, lv_color_hex(COLOR_DIVIDER_GREY_HEX), 0);
	lv_obj_set_style_text_font(lbl_ver, &lv_font_montserrat_16, 0);
	lv_obj_align(lbl_ver, LV_ALIGN_TOP_MID, 0, 122);

	lbl_prog_status = lv_label_create(scr_progress);
	lv_label_set_text(lbl_prog_status, "Initializing...");
	lv_obj_set_style_text_color(lbl_prog_status, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_prog_status, &lv_font_montserrat_18, 0);
	lv_obj_align(lbl_prog_status, LV_ALIGN_TOP_MID, 0, 210);

	bar_progress = lv_bar_create(scr_progress);
	lv_obj_set_size(bar_progress, 220, 16);
	lv_obj_align(bar_progress, LV_ALIGN_TOP_MID, 0, 255);
	lv_bar_set_range(bar_progress, 0, 100);
	lv_obj_set_style_bg_color(bar_progress, lv_color_black(), LV_PART_MAIN);
	lv_obj_set_style_border_color(bar_progress, lv_color_white(), LV_PART_MAIN);
	lv_obj_set_style_border_width(bar_progress, 2, LV_PART_MAIN);
	lv_obj_set_style_radius(bar_progress, 3, LV_PART_MAIN);
	lv_obj_set_style_bg_color(bar_progress, lv_color_hex(COLOR_TP_BLUE_HEX),
				  LV_PART_INDICATOR);
	lv_obj_set_style_radius(bar_progress, 3, LV_PART_INDICATOR);

	lv_obj_t *lbl_brand = lv_label_create(scr_progress);
	lv_label_set_text(lbl_brand, "Based On ThingPulse");
	lv_obj_set_style_text_color(lbl_brand, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_brand, &lv_font_montserrat_18, 0);
	lv_obj_align(lbl_brand, LV_ALIGN_BOTTOM_MID, 0, -16);
}

static void add_divider_line(lv_obj_t *parent, lv_point_precise_t *pts)
{
	lv_obj_t *line = lv_line_create(parent);

	lv_line_set_points(line, pts, 2);
	lv_obj_set_style_line_color(line, lv_color_hex(COLOR_DIVIDER_GREY_HEX), 0);
	lv_obj_set_style_line_width(line, 1, 0);
}

static void build_main_screen(void)
{
	scr_main = lv_obj_create(NULL);
	lv_obj_set_style_bg_color(scr_main, lv_color_black(), 0);
	lv_obj_set_style_bg_opa(scr_main, LV_OPA_COVER, 0);
	lv_obj_set_clickable(scr_main, false);

	/* --- 1. Top Day-of-Week, Time, and Date (y = 0..155) --- */
	lbl_weekday = lv_label_create(scr_main);
	lv_label_set_text(lbl_weekday, "---");
	lv_obj_set_style_text_color(lbl_weekday, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_weekday, &lv_font_montserrat_36, 0);
	lv_obj_align(lbl_weekday, LV_ALIGN_TOP_MID, 0, 4);

	/* Top-right settings gear icon button */
	lv_obj_t *btn_settings = lv_obj_create(scr_main);

	lv_obj_set_size(btn_settings, 56, 56);
	lv_obj_align(btn_settings, LV_ALIGN_TOP_RIGHT, 0, 0);
	lv_obj_set_ext_click_area(btn_settings, 12);
	lv_obj_set_style_bg_opa(btn_settings, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(btn_settings, 0, 0);
	lv_obj_set_style_pad_all(btn_settings, 0, 0);
	lv_obj_set_scrollable(btn_settings, false);
	lv_obj_add_event_cb(btn_settings, settings_btn_cb, LV_EVENT_CLICKED, NULL);

	lv_obj_t *img_gear = lv_image_create(btn_settings);

	lv_image_set_src(img_gear, &gear_icon);
	lv_obj_align(img_gear, LV_ALIGN_TOP_RIGHT, -6, 6);
	lv_obj_set_clickable(img_gear, false);

	lbl_time = lv_label_create(scr_main);
	lv_label_set_text(lbl_time, "00:00:00");
	lv_obj_set_style_text_color(lbl_time, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_time, &lv_font_montserrat_36, 0);
	lv_obj_align(lbl_time, LV_ALIGN_TOP_MID, -16, 54);

	lbl_ampm = lv_label_create(scr_main);
	lv_label_set_text(lbl_ampm, "am");
	lv_obj_set_style_text_color(lbl_ampm, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_ampm, &lv_font_montserrat_20, 0);
	lv_obj_align_to(lbl_ampm, lbl_time, LV_ALIGN_OUT_RIGHT_TOP, 6, 4);

	lbl_date = lv_label_create(scr_main);
	lv_label_set_text(lbl_date, "--/--/----");
	lv_obj_set_style_text_color(lbl_date, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_date, &lv_font_montserrat_36, 0);
	lv_obj_align(lbl_date, LV_ALIGN_TOP_MID, 0, 104);

	add_divider_line(scr_main, line_pts_1);

	/* --- 2. Current Weather & Sun Rise/Set (y = 156..349) --- */
	lbl_location = lv_label_create(scr_main);
	lv_label_set_text(lbl_location, app_settings_get_location()->name);
	lv_obj_set_style_text_color(lbl_location, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_location, &lv_font_montserrat_18, 0);
	lv_obj_align(lbl_location, LV_ALIGN_TOP_MID, 0, 160);

	lbl_weather_desc = lv_label_create(scr_main);
	lv_label_set_text(lbl_weather_desc, "Updating...");
	lv_obj_set_style_text_color(lbl_weather_desc, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_weather_desc, &lv_font_montserrat_16, 0);
	lv_obj_align(lbl_weather_desc, LV_ALIGN_TOP_MID, 0, 182);

	/* Left icon: Current Weather Condition (56x56) */
	img_current_weather = lv_image_create(scr_main);
	lv_image_set_src(img_current_weather, &weather_icon_n_a);
	lv_obj_set_pos(img_current_weather, 22, 202);
	lv_obj_set_clickable(img_current_weather, false);

	/* Large Current Temperature */
	lbl_current_temp = lv_label_create(scr_main);
	lv_label_set_text(lbl_current_temp, "--.-\xC2\xB0" "F");
	lv_obj_set_style_text_color(lbl_current_temp, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_current_temp, &lv_font_montserrat_36, 0);
	lv_obj_align(lbl_current_temp, LV_ALIGN_TOP_MID, 4, 210);

	/* Wind on right side */
	lv_obj_t *lbl_wind_hdr = lv_label_create(scr_main);
	lv_label_set_text(lbl_wind_hdr, "Wind");
	lv_obj_set_style_text_color(lbl_wind_hdr, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_wind_hdr, &lv_font_montserrat_16, 0);
	lv_obj_set_pos(lbl_wind_hdr, 246, 198);

	lbl_wind_dir = lv_label_create(scr_main);
	lv_label_set_text(lbl_wind_dir, "--");
	lv_obj_set_style_text_color(lbl_wind_dir, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_wind_dir, &lv_font_montserrat_16, 0);
	lv_obj_set_pos(lbl_wind_dir, 232, 218);

	lbl_wind_speed = lv_label_create(scr_main);
	lv_label_set_text(lbl_wind_speed, "-- mph");
	lv_obj_set_style_text_color(lbl_wind_speed, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_wind_speed, &lv_font_montserrat_16, 0);
	lv_obj_set_pos(lbl_wind_speed, 236, 238);

	/* Bottom sub-row of Current Weather: Humidity | Pressure | Sun Rise/Set */
	lv_obj_t *lbl_hum_hdr = lv_label_create(scr_main);
	lv_label_set_text(lbl_hum_hdr, "Humidity");
	lv_obj_set_style_text_color(lbl_hum_hdr, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_hum_hdr, &lv_font_montserrat_16, 0);
	lv_obj_set_pos(lbl_hum_hdr, 8, 268);

	lbl_humidity_val = lv_label_create(scr_main);
	lv_label_set_text(lbl_humidity_val, "--%");
	lv_obj_set_style_text_color(lbl_humidity_val, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_humidity_val, &lv_font_montserrat_18, 0);
	lv_obj_set_pos(lbl_humidity_val, 22, 294);

	lv_obj_t *lbl_pres_hdr = lv_label_create(scr_main);
	lv_label_set_text(lbl_pres_hdr, "Pressure");
	lv_obj_set_style_text_color(lbl_pres_hdr, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_pres_hdr, &lv_font_montserrat_16, 0);
	lv_obj_align(lbl_pres_hdr, LV_ALIGN_TOP_MID, -16, 268);

	lbl_pressure_val = lv_label_create(scr_main);
	lv_label_set_text(lbl_pressure_val, "---- hPa");
	lv_obj_set_style_text_color(lbl_pressure_val, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_pressure_val, &lv_font_montserrat_18, 0);
	lv_obj_align(lbl_pressure_val, LV_ALIGN_TOP_MID, -16, 294);

	lv_obj_t *lbl_sun_hdr = lv_label_create(scr_main);
	lv_label_set_text(lbl_sun_hdr, "Sun");
	lv_obj_set_style_text_color(lbl_sun_hdr, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_sun_hdr, &lv_font_montserrat_16, 0);
	lv_obj_set_pos(lbl_sun_hdr, 240, 268);

	lbl_sunrise = lv_label_create(scr_main);
	lv_label_set_text(lbl_sunrise, "R: --:--");
	lv_obj_set_style_text_color(lbl_sunrise, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_sunrise, &lv_font_montserrat_16, 0);
	lv_obj_set_pos(lbl_sunrise, 210, 292);

	lbl_sunset = lv_label_create(scr_main);
	lv_label_set_text(lbl_sunset, "S: --:--");
	lv_obj_set_style_text_color(lbl_sunset, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_sunset, &lv_font_montserrat_16, 0);
	lv_obj_set_pos(lbl_sunset, 210, 316);

	add_divider_line(scr_main, line_pts_2);

	/* --- 3. Bottom Next 4-Day Forecast (y = 350..480) --- */
	for (int i = 0; i < MAX_FORECASTS; i++) {
		int32_t col_x_offset = -120 + (i * 80); /* centers at x=40, 120, 200, 280 */

		lbl_fc_day[i] = lv_label_create(scr_main);
		lv_label_set_text(lbl_fc_day[i], "---");
		lv_obj_set_style_text_color(lbl_fc_day[i], lv_color_hex(COLOR_TP_BLUE_HEX), 0);
		lv_obj_set_style_text_font(lbl_fc_day[i], &lv_font_montserrat_20, 0);
		lv_obj_align(lbl_fc_day[i], LV_ALIGN_TOP_MID, col_x_offset, 356);

		lbl_fc_temp[i] = lv_label_create(scr_main);
		lv_label_set_text(lbl_fc_temp[i], "--\xC2\xB0");
		lv_obj_set_style_text_color(lbl_fc_temp[i], lv_color_white(), 0);
		lv_obj_set_style_text_font(lbl_fc_temp[i], &lv_font_montserrat_16, 0);
		lv_obj_align(lbl_fc_temp[i], LV_ALIGN_TOP_MID, col_x_offset, 386);

		img_fc_cond[i] = lv_image_create(scr_main);
		lv_image_set_src(img_fc_cond[i], &weather_icon_n_a);
		lv_obj_align(img_fc_cond[i], LV_ALIGN_TOP_MID, col_x_offset, 414);
		lv_obj_set_clickable(img_fc_cond[i], false);
	}
}

static lv_obj_t *create_setting_row(lv_obj_t *parent, int32_t y_pos,
				    const char *title,
				    const char *left_opt,
				    const char *right_opt)
{
	lv_obj_t *card = lv_obj_create(parent);

	lv_obj_set_size(card, 296, 62);
	lv_obj_align(card, LV_ALIGN_TOP_MID, 0, y_pos);
	lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_CARD_BG_HEX), 0);
	lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
	lv_obj_set_style_border_color(card, lv_color_hex(COLOR_DIVIDER_GREY_HEX), 0);
	lv_obj_set_style_border_width(card, 1, 0);
	lv_obj_set_style_radius(card, 8, 0);
	lv_obj_set_style_pad_all(card, 6, 0);
	lv_obj_set_scrollable(card, false);

	lv_obj_t *lbl_title = lv_label_create(card);

	lv_label_set_text(lbl_title, title);
	lv_obj_set_style_text_color(lbl_title, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_14, 0);
	lv_obj_align(lbl_title, LV_ALIGN_TOP_MID, 0, 0);

	lv_obj_t *sw = lv_switch_create(card);

	lv_obj_set_size(sw, 56, 26);
	lv_obj_align(sw, LV_ALIGN_BOTTOM_MID, 0, -2);
	lv_obj_set_style_bg_color(sw, lv_color_hex(COLOR_DIVIDER_GREY_HEX), LV_PART_MAIN);
	lv_obj_set_style_bg_color(sw, lv_color_hex(COLOR_TP_BLUE_HEX),
				  LV_PART_INDICATOR | LV_STATE_CHECKED);

	lv_obj_t *lbl_left = lv_label_create(card);

	lv_label_set_text(lbl_left, left_opt);
	lv_obj_set_style_text_color(lbl_left, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_left, &lv_font_montserrat_16, 0);
	lv_obj_align_to(lbl_left, sw, LV_ALIGN_OUT_LEFT_MID, -14, 0);

	lv_obj_t *lbl_right = lv_label_create(card);

	lv_label_set_text(lbl_right, right_opt);
	lv_obj_set_style_text_color(lbl_right, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_right, &lv_font_montserrat_16, 0);
	lv_obj_align_to(lbl_right, sw, LV_ALIGN_OUT_RIGHT_MID, 14, 0);

	return sw;
}

static void build_location_selector(lv_obj_t *parent, int32_t y_pos)
{
	lv_obj_t *card = lv_obj_create(parent);

	lv_obj_set_size(card, 296, 138);
	lv_obj_align(card, LV_ALIGN_TOP_MID, 0, y_pos);
	lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_CARD_BG_HEX), 0);
	lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
	lv_obj_set_style_border_color(card, lv_color_hex(COLOR_DIVIDER_GREY_HEX), 0);
	lv_obj_set_style_border_width(card, 1, 0);
	lv_obj_set_style_radius(card, 8, 0);
	lv_obj_set_style_pad_all(card, 6, 0);
	lv_obj_set_scrollable(card, false);

	lv_obj_t *lbl_title = lv_label_create(card);

	lv_label_set_text(lbl_title, "Location");
	lv_obj_set_style_text_color(lbl_title, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_14, 0);
	lv_obj_align(lbl_title, LV_ALIGN_TOP_MID, 0, 0);

	lv_obj_t *list = lv_obj_create(card);

	lv_obj_set_size(list, 278, 102);
	lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, 0);
	lv_obj_set_style_bg_color(list, lv_color_black(), 0);
	lv_obj_set_style_bg_opa(list, LV_OPA_COVER, 0);
	lv_obj_set_style_border_color(list, lv_color_hex(COLOR_DIVIDER_GREY_HEX), 0);
	lv_obj_set_style_border_width(list, 1, 0);
	lv_obj_set_style_radius(list, 6, 0);
	lv_obj_set_style_pad_all(list, 4, 0);
	lv_obj_set_style_pad_row(list, 4, 0);
	lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);

	for (uint8_t i = 0; i < (uint8_t)WEATHER_LOCATIONS_COUNT; i++) {
		lv_obj_t *btn = lv_button_create(list);

		lv_obj_set_size(btn, LV_PCT(100), 30);
		lv_obj_set_style_radius(btn, 4, 0);
		lv_obj_set_style_shadow_width(btn, 0, 0);
		lv_obj_add_event_cb(btn, loc_btn_cb, LV_EVENT_CLICKED,
				    (void *)(uintptr_t)i);

		lv_obj_t *lbl = lv_label_create(btn);

		lv_label_set_text(lbl, WEATHER_LOCATIONS[i].name);
		lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
		lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
		lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 6, 0);

		loc_btns[i] = btn;
	}
}

static void build_settings_screen(void)
{
	scr_settings = lv_obj_create(NULL);
	lv_obj_set_style_bg_color(scr_settings, lv_color_black(), 0);
	lv_obj_set_style_bg_opa(scr_settings, LV_OPA_COVER, 0);

	lv_obj_t *lbl_hdr = lv_label_create(scr_settings);

	lv_label_set_text(lbl_hdr, "Settings");
	lv_obj_set_style_text_color(lbl_hdr, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_text_font(lbl_hdr, &lv_font_montserrat_36, 0);
	lv_obj_align(lbl_hdr, LV_ALIGN_TOP_MID, 0, 8);

	add_divider_line(scr_settings, line_pts_settings);

	sw_time_24h = create_setting_row(scr_settings, 62, "Time Format", "am/pm", "24 hr");
	sw_temp_c   = create_setting_row(scr_settings, 132, "Temperature", "\xC2\xB0" "F", "\xC2\xB0" "C");
	sw_wind_ms  = create_setting_row(scr_settings, 202, "Wind Speed", "mph", "m/s");
	build_location_selector(scr_settings, 272);

	lv_obj_t *btn_ok = lv_button_create(scr_settings);

	lv_obj_set_size(btn_ok, 160, 44);
	lv_obj_align(btn_ok, LV_ALIGN_BOTTOM_MID, 0, -14);
	lv_obj_set_style_bg_color(btn_ok, lv_color_hex(COLOR_TP_BLUE_HEX), 0);
	lv_obj_set_style_radius(btn_ok, 8, 0);
	lv_obj_add_event_cb(btn_ok, settings_ok_cb, LV_EVENT_CLICKED, NULL);

	lv_obj_t *lbl_ok = lv_label_create(btn_ok);

	lv_label_set_text(lbl_ok, "Ok");
	lv_obj_set_style_text_color(lbl_ok, lv_color_white(), 0);
	lv_obj_set_style_text_font(lbl_ok, &lv_font_montserrat_20, 0);
	lv_obj_center(lbl_ok);
}

void gui_init(void)
{
	build_progress_screen();
	build_main_screen();
	build_settings_screen();

	lv_screen_load(scr_progress);
	lv_timer_handler();
}
