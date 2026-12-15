/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Persistent user display settings backed by Zephyr NVS.
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/kvss/nvs.h>
#include <zephyr/logging/log.h>
#include <zephyr/storage/flash_map.h>

#include "app_settings.h"

LOG_MODULE_REGISTER(app_settings, LOG_LEVEL_INF);

#define NVS_PARTITION        storage_partition
#define NVS_PARTITION_DEVICE PARTITION_DEVICE(NVS_PARTITION)
#define NVS_PARTITION_OFFSET PARTITION_OFFSET(NVS_PARTITION)
#define NVS_SETTINGS_ID      1U

static struct nvs_fs nvs;
static bool nvs_ready;

static struct app_settings g_settings = {
	.is_24h = false,
	.is_celsius = false,
	.is_ms = false,
	.location_idx = DEFAULT_LOCATION_IDX,
};

void app_settings_init(void)
{
	struct flash_pages_info info;
	int rc;

	nvs.flash_device = NVS_PARTITION_DEVICE;
	if (!device_is_ready(nvs.flash_device)) {
		LOG_ERR("NVS flash device not ready; using defaults");
		return;
	}

	nvs.offset = NVS_PARTITION_OFFSET;
	rc = flash_get_page_info_by_offs(nvs.flash_device, nvs.offset, &info);
	if (rc != 0) {
		LOG_ERR("Unable to get flash page info (rc=%d); using defaults", rc);
		return;
	}

	nvs.sector_size = info.size;
	nvs.sector_count = 3U;

	rc = nvs_mount(&nvs);
	if (rc != 0) {
		LOG_ERR("NVS mount failed (rc=%d); using defaults", rc);
		return;
	}

	nvs_ready = true;

	struct app_settings loaded;
	ssize_t bytes = nvs_read(&nvs, NVS_SETTINGS_ID, &loaded, sizeof(loaded));

	if (bytes == (ssize_t)sizeof(loaded)) {
		g_settings = loaded;
		if (g_settings.location_idx >= WEATHER_LOCATIONS_COUNT) {
			g_settings.location_idx = DEFAULT_LOCATION_IDX;
		}
		LOG_INF("Loaded settings from NVS: 24h=%d, C=%d, m/s=%d, loc=%u (%s)",
			g_settings.is_24h, g_settings.is_celsius, g_settings.is_ms,
			g_settings.location_idx,
			WEATHER_LOCATIONS[g_settings.location_idx].name);
	} else if (bytes == 3) {
		g_settings.is_24h = loaded.is_24h;
		g_settings.is_celsius = loaded.is_celsius;
		g_settings.is_ms = loaded.is_ms;
		g_settings.location_idx = DEFAULT_LOCATION_IDX;
		LOG_INF("Upgraded v1 NVS settings: 24h=%d, C=%d, m/s=%d, loc=%u",
			g_settings.is_24h, g_settings.is_celsius, g_settings.is_ms,
			g_settings.location_idx);
	} else {
		LOG_INF("No saved settings in NVS (rc=%zd); using defaults (am/pm, F, mph, %s)",
			bytes, WEATHER_LOCATIONS[DEFAULT_LOCATION_IDX].name);
	}
}

const struct app_settings *app_settings_get(void)
{
	return &g_settings;
}

const struct weather_location *app_settings_get_location(void)
{
	uint8_t idx = g_settings.location_idx;

	if (idx >= WEATHER_LOCATIONS_COUNT) {
		idx = DEFAULT_LOCATION_IDX;
	}
	return &WEATHER_LOCATIONS[idx];
}

int app_settings_save(const struct app_settings *cfg)
{
	if (!cfg) {
		return -EINVAL;
	}

	g_settings = *cfg;
	if (g_settings.location_idx >= WEATHER_LOCATIONS_COUNT) {
		g_settings.location_idx = DEFAULT_LOCATION_IDX;
	}

	if (!nvs_ready) {
		LOG_WRN("NVS not ready; settings applied in RAM only");
		return -ENODEV;
	}

	ssize_t rc = nvs_write(&nvs, NVS_SETTINGS_ID, &g_settings, sizeof(g_settings));

	if (rc < 0) {
		LOG_ERR("Failed to write settings to NVS (rc=%zd)", rc);
		return (int)rc;
	}

	LOG_INF("Saved settings to NVS: 24h=%d, C=%d, m/s=%d, loc=%u (%s)",
		g_settings.is_24h, g_settings.is_celsius, g_settings.is_ms,
		g_settings.location_idx,
		WEATHER_LOCATIONS[g_settings.location_idx].name);
	return 0;
}
