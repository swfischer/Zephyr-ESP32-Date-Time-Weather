/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Main application entry point and event loop.
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>

#include <lvgl.h>

#include "settings.h"
#include "app_settings.h"
#include "external.h"
#include "weather.h"
#include "gui.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

static void update_all_weather_data(void)
{
	gui_show_progress("Updating time...", 30);
	external_sync_time_sntp();

	gui_show_progress("Updating weather...", 70);
	weather_fetch_current();

	gui_show_progress("Updating forecast...", 90);
	weather_fetch_forecast();

	gui_show_progress("Ready", 100);
	gui_pump_ms(300);

	gui_update_time();
	gui_update_weather();
	gui_show_main_screen();
}

int main(void)
{
	const struct device *display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

	if (!device_is_ready(display_dev)) {
		LOG_ERR("Display device not ready");
		return -ENODEV;
	}

	app_settings_init();
	gui_init();
	display_blanking_off(display_dev);

	gui_show_progress("Starting WiFi...", 10);
	external_connect_wifi();

	update_all_weather_data();

	int64_t last_clock_tick = k_uptime_get();
	int64_t last_weather_update = k_uptime_get();
	const int64_t update_interval_ms = (int64_t)UPDATE_INTERVAL_MINUTES * 60LL * 1000LL;

	while (1) {
		int64_t now = k_uptime_get();

		if (now - last_clock_tick >= 1000) {
			last_clock_tick = now;
			gui_update_time();
		}

		if (gui_take_force_refresh() ||
		    (now - last_weather_update >= update_interval_ms)) {
			last_weather_update = now;
			update_all_weather_data();
		}

		lv_timer_handler();
		k_msleep(20);
	}

	return 0;
}
