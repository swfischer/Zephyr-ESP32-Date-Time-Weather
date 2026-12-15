/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Persistent user display settings backed by Zephyr NVS.
 */

#ifndef DATE_TIME_WEATHER_APP_SETTINGS_H_
#define DATE_TIME_WEATHER_APP_SETTINGS_H_

#include <stdbool.h>
#include <stdint.h>

#include "settings.h"

struct app_settings {
	bool is_24h;          /* false = am/pm (default), true = 24-hour */
	bool is_celsius;      /* false = F (default), true = C */
	bool is_ms;           /* false = mph (default), true = m/s */
	uint8_t location_idx; /* index into WEATHER_LOCATIONS (default 0) */
};

/**
 * @brief Mount Zephyr NVS and load persisted user settings (or defaults).
 */
void app_settings_init(void);

/**
 * @brief Get the current active user settings.
 */
const struct app_settings *app_settings_get(void);

/**
 * @brief Get the currently selected weather location (ID and display name).
 */
const struct weather_location *app_settings_get_location(void);

/**
 * @brief Update active settings and persist them to Zephyr NVS.
 *
 * @param cfg New settings to apply and save.
 * @return 0 on success, negative errno on NVS write failure.
 */
int app_settings_save(const struct app_settings *cfg);

#endif /* DATE_TIME_WEATHER_APP_SETTINGS_H_ */
