/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * LVGL GUI construction, screen transitions, and touch handling interface.
 */

#ifndef DATE_TIME_WEATHER_GUI_H_
#define DATE_TIME_WEATHER_GUI_H_

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Build the progress and main weather LVGL screens and load the progress screen.
 */
void gui_init(void);

/**
 * @brief Display the startup/update progress screen with the given status text and percentage.
 */
void gui_show_progress(const char *text, int32_t percent);

/**
 * @brief Switch the active LVGL screen to the main weather screen.
 */
void gui_show_main_screen(void);

/**
 * @brief Update the date and 1-second clock labels on the main screen.
 */
void gui_update_time(void);

/**
 * @brief Update the current weather, 4-day forecast, and sun/moon labels on the main screen.
 */
void gui_update_weather(void);

/**
 * @brief Pump the LVGL timer handler for the specified duration in milliseconds.
 */
void gui_pump_ms(int32_t duration_ms);

/**
 * @brief Check and clear the manual refresh flag triggered via touchscreen tap.
 *
 * @return true if a manual weather refresh was requested, false otherwise.
 */
bool gui_take_force_refresh(void);

#endif /* DATE_TIME_WEATHER_GUI_H_ */
