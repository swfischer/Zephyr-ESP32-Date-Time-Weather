/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * External Wi-Fi, SNTP, and HTTP socket connectivity implementation.
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/net_event.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/sntp.h>
#include <zephyr/sys/clock.h>

#include <stdio.h>
#include <string.h>

#include "settings.h"
#include "external.h"
#include "gui.h"

LOG_MODULE_REGISTER(external, LOG_LEVEL_INF);

static bool g_wifi_connected;
static bool g_dhcp_bound;

static K_SEM_DEFINE(wifi_conn_sem, 0, 1);
static K_SEM_DEFINE(dhcp_bound_sem, 0, 1);

static struct net_mgmt_event_callback wifi_mgmt_cb;
static struct net_mgmt_event_callback ipv4_mgmt_cb;

static void wifi_mgmt_event_handler(struct net_mgmt_event_callback *cb,
				    uint64_t mgmt_event, struct net_if *iface)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(iface);

	if (mgmt_event == NET_EVENT_WIFI_CONNECT_RESULT) {
		const struct wifi_status *status = (const struct wifi_status *)cb->info;

		if (status && status->status == 0) {
			LOG_INF("Wi-Fi connected to %s", WIFI_SSID);
			g_wifi_connected = true;
			k_sem_give(&wifi_conn_sem);
		} else {
			LOG_WRN("Wi-Fi connection failed (status=%d)",
				status ? status->status : -1);
		}
	} else if (mgmt_event == NET_EVENT_WIFI_DISCONNECT_RESULT) {
		LOG_WRN("Wi-Fi disconnected");
		g_wifi_connected = false;
	}
}

static void ipv4_mgmt_event_handler(struct net_mgmt_event_callback *cb,
				    uint64_t mgmt_event, struct net_if *iface)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(iface);

	if (mgmt_event == NET_EVENT_IPV4_DHCP_BOUND) {
		LOG_INF("DHCPv4 IP address acquired");
		g_dhcp_bound = true;
		k_sem_give(&dhcp_bound_sem);
	}
}

int external_connect_wifi(void)
{
	struct net_if *iface = net_if_get_wifi_sta();

	if (!iface) {
		iface = net_if_get_default();
	}
	if (!iface) {
		LOG_ERR("No Wi-Fi network interface found");
		return -ENODEV;
	}

	net_mgmt_init_event_callback(&wifi_mgmt_cb, wifi_mgmt_event_handler,
				     NET_EVENT_WIFI_CONNECT_RESULT |
				     NET_EVENT_WIFI_DISCONNECT_RESULT);
	net_mgmt_add_event_callback(&wifi_mgmt_cb);

	net_mgmt_init_event_callback(&ipv4_mgmt_cb, ipv4_mgmt_event_handler,
				     NET_EVENT_IPV4_DHCP_BOUND);
	net_mgmt_add_event_callback(&ipv4_mgmt_cb);

	net_dhcpv4_start(iface);

	struct wifi_connect_req_params params = { 0 };

	params.ssid = (const uint8_t *)WIFI_SSID;
	params.ssid_length = strlen(WIFI_SSID);
	params.psk = (const uint8_t *)WIFI_PASSWORD;
	params.psk_length = strlen(WIFI_PASSWORD);
	params.security = WIFI_SECURITY_TYPE_PSK;
	params.channel = WIFI_CHANNEL_ANY;
	params.band = WIFI_FREQ_BAND_2_4_GHZ;
	params.mfp = WIFI_MFP_OPTIONAL;

	/* Wait briefly for the ESP32 Wi-Fi driver to finish initialization */
	gui_pump_ms(500);

	for (int attempt = 1; attempt <= 5; attempt++) {
		LOG_INF("Requesting Wi-Fi connection to '%s' (attempt %d)...",
			WIFI_SSID, attempt);

		k_sem_reset(&wifi_conn_sem);
		int ret = net_mgmt(NET_REQUEST_WIFI_CONNECT, iface,
				   &params, sizeof(params));
		if (ret < 0 && ret != -EALREADY) {
			LOG_WRN("NET_REQUEST_WIFI_CONNECT returned %d", ret);
		}

		/* Wait up to 10s for connection while keeping LVGL responsive */
		for (int i = 0; i < 100; i++) {
			if (k_sem_take(&wifi_conn_sem, K_NO_WAIT) == 0 || g_wifi_connected) {
				break;
			}
			gui_pump_ms(100);
		}

		if (g_wifi_connected) {
			break;
		}
	}

	if (!g_wifi_connected) {
		LOG_ERR("Failed to connect to Wi-Fi '%s'", WIFI_SSID);
		return -ETIMEDOUT;
	}

	/* Wait up to 15s for DHCPv4 address */
	LOG_INF("Waiting for DHCPv4 lease...");
	for (int i = 0; i < 150; i++) {
		if (k_sem_take(&dhcp_bound_sem, K_NO_WAIT) == 0 || g_dhcp_bound) {
			return 0;
		}
		gui_pump_ms(100);
	}

	LOG_WRN("DHCPv4 timeout, continuing...");
	return 0;
}

int external_sync_time_sntp(void)
{
	struct sntp_time s_time;
	int ret = -1;

	for (int attempt = 1; attempt <= 3; attempt++) {
		LOG_INF("Querying SNTP server %s (attempt %d)...", NTP_SERVER, attempt);
		ret = sntp_simple(NTP_SERVER, 5000, &s_time);
		if (ret == 0) {
			struct timespec ts = {
				.tv_sec = (time_t)s_time.seconds,
				.tv_nsec = 0,
			};
			sys_clock_settime(SYS_CLOCK_REALTIME, &ts);
			LOG_INF("SNTP synchronized: epoch=%lld", (long long)s_time.seconds);
			return 0;
		}
		LOG_WRN("SNTP attempt %d failed: %d", attempt, ret);
		gui_pump_ms(500);
	}
	return ret;
}

int external_http_get_socket(const char *host, const char *port, const char *request_path)
{
	struct zsock_addrinfo hints = {
		.ai_family = AF_INET,
		.ai_socktype = SOCK_STREAM,
	};
	struct zsock_addrinfo *res = NULL;

	int err = zsock_getaddrinfo(host, port, &hints, &res);

	if (err != 0 || !res) {
		LOG_ERR("DNS lookup failed for %s (err=%d)", host, err);
		return -EHOSTUNREACH;
	}

	int sock = zsock_socket(res->ai_family, res->ai_socktype, res->ai_protocol);

	if (sock < 0) {
		LOG_ERR("Failed to create socket: %d", errno);
		zsock_freeaddrinfo(res);
		return -errno;
	}

	if (zsock_connect(sock, res->ai_addr, res->ai_addrlen) < 0) {
		LOG_ERR("Failed to connect to %s: %d", host, errno);
		zsock_close(sock);
		zsock_freeaddrinfo(res);
		return -errno;
	}
	zsock_freeaddrinfo(res);

	char req[320];
	int req_len = snprintf(req, sizeof(req),
			       "GET %s HTTP/1.0\r\n"
			       "Host: %s\r\n"
			       "User-Agent: Zephyr-DateTime-Weather/1.0\r\n"
			       "Connection: close\r\n\r\n",
			       request_path, host);

	int sent = 0;

	while (sent < req_len) {
		int n = zsock_send(sock, req + sent, req_len - sent, 0);

		if (n <= 0) {
			zsock_close(sock);
			return -EIO;
		}
		sent += n;
	}

	return sock;
}
