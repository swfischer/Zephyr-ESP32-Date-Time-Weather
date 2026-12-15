/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * External Wi-Fi, SNTP, and HTTP socket connectivity interface.
 */

#ifndef DATE_TIME_WEATHER_EXTERNAL_H_
#define DATE_TIME_WEATHER_EXTERNAL_H_

/**
 * @brief Connect to the configured Wi-Fi network and wait for a DHCPv4 lease.
 *
 * @return 0 on success, negative errno on failure.
 */
int external_connect_wifi(void);

/**
 * @brief Synchronize the system realtime clock with the configured SNTP server.
 *
 * @return 0 on success, negative errno on failure.
 */
int external_sync_time_sntp(void);

/**
 * @brief Open a TCP connection to an HTTP server and send a GET request.
 *
 * @param host         Server hostname (e.g. "api.openweathermap.org")
 * @param port         Server port string (e.g. "80")
 * @param request_path Request URI path and query string
 * @return Connected socket descriptor (>= 0) on success, negative errno on failure.
 */
int external_http_get_socket(const char *host, const char *port, const char *request_path);

#endif /* DATE_TIME_WEATHER_EXTERNAL_H_ */
