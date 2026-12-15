/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Weather condition icons (56x56 RGB565) converted from ThingPulse assets.
 */

#ifndef DATE_TIME_WEATHER_WEATHER_ICONS_H_
#define DATE_TIME_WEATHER_WEATHER_ICONS_H_

#include <lvgl.h>
#include <stdbool.h>
#include <stdint.h>

#define WEATHER_ICON_SIZE 56

extern const lv_image_dsc_t weather_icon_clear_day;
extern const lv_image_dsc_t weather_icon_clear_night;
extern const lv_image_dsc_t weather_icon_partly_cloudy_day;
extern const lv_image_dsc_t weather_icon_partly_cloudy_night;
extern const lv_image_dsc_t weather_icon_cloudy;
extern const lv_image_dsc_t weather_icon_drizzle;
extern const lv_image_dsc_t weather_icon_light_rain;
extern const lv_image_dsc_t weather_icon_rain;
extern const lv_image_dsc_t weather_icon_extreme_rain;
extern const lv_image_dsc_t weather_icon_thunderstorm;
extern const lv_image_dsc_t weather_icon_snow;
extern const lv_image_dsc_t weather_icon_sleet;
extern const lv_image_dsc_t weather_icon_fog;
extern const lv_image_dsc_t weather_icon_unknown;
extern const lv_image_dsc_t weather_icon_n_a;

/**
 * @brief Map an OpenWeatherMap condition ID to the corresponding LVGL icon descriptor.
 *
 * @param id       OpenWeatherMap weather condition code (e.g. 800, 801, 500).
 * @param is_night True if current observation is outside sunrise..sunset.
 * @return Pointer to the matching 56x56 lv_image_dsc_t.
 */
const lv_image_dsc_t *weather_icon_get(uint16_t id, bool is_night);

#endif /* DATE_TIME_WEATHER_WEATHER_ICONS_H_ */
