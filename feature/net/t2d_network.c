#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/posix/arpa/inet.h>
#include <zephyr/posix/netdb.h>
#include <zephyr/posix/poll.h>
#include <zephyr/posix/unistd.h>
#include <zephyr/sys/util.h>

#if defined(CONFIG_T2D_NETWORK_PROTOCOL_HTTPS)
#include <zephyr/net/tls_credentials.h>
#endif

#if defined(CONFIG_T2D_NETWORK_PROTOCOL_MQTT)
#include <zephyr/net/mqtt.h>
#endif

#include "t2d_network.h"
#include "t2d_storage.h"

LOG_MODULE_REGISTER(t2d_network, LOG_LEVEL_INF);

#define T2D_URI_SCHEME_MAX  6
#define T2D_URI_HOST_MAX    128
#define T2D_URI_PORT_MAX    6
#define T2D_URI_PATH_MAX    160
#define T2D_HTTP_RESPONSE_MAX 512

struct t2d_uri {
	char scheme[T2D_URI_SCHEME_MAX + 1];
	char host[T2D_URI_HOST_MAX];
	char port[T2D_URI_PORT_MAX];
	char path[T2D_URI_PATH_MAX];
};

static int t2d_parse_uri(const char *url, struct t2d_uri *uri)
{
	const char *scheme_end;
	const char *host_start;
	const char *path_start;
	const char *port_start;
	size_t scheme_len;
	size_t host_len;
	size_t path_len;
	size_t port_len;

	if (!url || !uri) {
		return -EINVAL;
	}

	scheme_end = strstr(url, "://");
	if (!scheme_end) {
		return -EINVAL;
	}
	scheme_len = (size_t)(scheme_end - url);
	if (!scheme_len || scheme_len > T2D_URI_SCHEME_MAX) {
		return -EINVAL;
	}

	memcpy(uri->scheme, url, scheme_len);
	uri->scheme[scheme_len] = '\0';
	host_start = scheme_end + 3;
	path_start = strchr(host_start, '/');
	if (!path_start) {
		path_start = host_start + strlen(host_start);
	}

	port_start = memchr(host_start, ':', (size_t)(path_start - host_start));
	if (port_start) {
		host_len = (size_t)(port_start - host_start);
		port_len = (size_t)(path_start - port_start - 1);
		if (!port_len || port_len >= sizeof(uri->port)) {
			return -ENAMETOOLONG;
		}
		memcpy(uri->port, port_start + 1, port_len);
		uri->port[port_len] = '\0';
	} else {
		host_len = (size_t)(path_start - host_start);
		uri->port[0] = '\0';
	}

	if (!host_len || host_len >= sizeof(uri->host)) {
		return -ENAMETOOLONG;
	}
	memcpy(uri->host, host_start, host_len);
	uri->host[host_len] = '\0';

	path_len = strlen(path_start);
	if (!path_len) {
		strcpy(uri->path, "/");
	} else if (path_len < sizeof(uri->path)) {
		memcpy(uri->path, path_start, path_len + 1);
	} else {
		return -ENAMETOOLONG;
	}

	return 0;
}

static int t2d_connect(const struct t2d_uri *uri, bool tls)
{
	struct addrinfo hints = {
		.ai_socktype = SOCK_STREAM,
		.ai_flags = AI_NUMERICSERV,
	};
	struct addrinfo *result;
	const char *port;
	int protocol = IPPROTO_TCP;
	int fd;
	int err;

	port = uri->port;
	if (!port[0]) {
		port = tls ? "443" : "80";
	}

	err = getaddrinfo(uri->host, port, &hints, &result);
	if (err) {
		LOG_ERR("DNS lookup failed for %s: %d", uri->host, err);
		return -EHOSTUNREACH;
	}

#if defined(CONFIG_T2D_NETWORK_PROTOCOL_HTTPS)
	if (tls) {
		protocol = IPPROTO_TLS_1_2;
	}
#else
	if (tls) {
		freeaddrinfo(result);
		return -ENOTSUP;
	}
#endif

	fd = socket(result->ai_family, SOCK_STREAM, protocol);
	if (fd < 0) {
		err = -errno;
		freeaddrinfo(result);
		return err;
	}

#if defined(CONFIG_T2D_NETWORK_PROTOCOL_HTTPS)
	if (tls) {
		const sec_tag_t sec_tags[] = { CONFIG_T2D_TLS_SEC_TAG };
		const int verify = TLS_PEER_VERIFY_REQUIRED;

		err = setsockopt(fd, SOL_TLS, TLS_PEER_VERIFY, &verify, sizeof(verify));
		if (!err) {
			err = setsockopt(fd, SOL_TLS, TLS_SEC_TAG_LIST, sec_tags, sizeof(sec_tags));
		}
		if (!err) {
			err = setsockopt(fd, SOL_TLS, TLS_HOSTNAME, uri->host, strlen(uri->host));
		}
		if (err) {
			err = -errno;
			(void)close(fd);
			freeaddrinfo(result);
			return err;
		}
	}
#endif

	err = connect(fd, result->ai_addr, result->ai_addrlen);
	freeaddrinfo(result);
	if (err) {
		err = -errno;
		(void)close(fd);
		return err;
	}

	return fd;
}

static int t2d_send_all(int fd, const char *buffer, size_t length)
{
	while (length) {
		ssize_t sent = send(fd, buffer, length, 0);

		if (sent < 0) {
			return -errno;
		}
		buffer += sent;
		length -= (size_t)sent;
	}

	return 0;
}

static int t2d_http_get(const struct t2d_uri *uri, bool tls)
{
	char request[384];
	char response[T2D_HTTP_RESPONSE_MAX];
	int fd;
	int request_len;
	ssize_t response_len;
	int err;

	fd = t2d_connect(uri, tls);
	if (fd < 0) {
		return fd;
	}

	request_len = snprintk(request, sizeof(request),
		"GET %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n",
		uri->path, uri->host);
	if (request_len < 0 || request_len >= sizeof(request)) {
		(void)close(fd);
		return -ENOBUFS;
	}

	err = t2d_send_all(fd, request, (size_t)request_len);
	if (!err) {
		response_len = recv(fd, response, sizeof(response) - 1, 0);
		if (response_len < 0) {
			err = -errno;
		} else {
			response[response_len] = '\0';
			LOG_INF("%s response: %.*s", tls ? "HTTPS" : "HTTP",
				(int)response_len, response);
		}
	}

	(void)close(fd);
	return err;
}

#if defined(CONFIG_T2D_NETWORK_PROTOCOL_MQTT)
static struct mqtt_client mqtt_client;
static struct sockaddr_storage mqtt_broker;
static uint8_t mqtt_rx_buffer[512];
static uint8_t mqtt_tx_buffer[512];
static bool mqtt_connected;

static void mqtt_event_handler(struct mqtt_client *client, const struct mqtt_evt *evt)
{
	ARG_UNUSED(client);

	if (evt->type == MQTT_EVT_CONNACK) {
		mqtt_connected = (evt->result == 0);
		LOG_INF("MQTT CONNACK: %d", evt->result);
	}
}

static int t2d_mqtt_publish(const struct t2d_uri *uri, const char *url)
{
	struct addrinfo hints = {
		.ai_socktype = SOCK_STREAM,
		.ai_flags = AI_NUMERICSERV,
	};
	struct addrinfo *result;
	struct pollfd fds[1];
	struct mqtt_publish_param publish = { 0 };
	const char *port = uri->port[0] ? uri->port : "1883";
	const char *topic = (uri->path[0] == '/' && uri->path[1]) ? uri->path + 1 : "t2d/url";
	int err;

	err = getaddrinfo(uri->host, port, &hints, &result);
	if (err) {
		return -EHOSTUNREACH;
	}
	memcpy(&mqtt_broker, result->ai_addr, result->ai_addrlen);
	freeaddrinfo(result);

	mqtt_client_init(&mqtt_client);
	mqtt_client.broker = (struct sockaddr *)&mqtt_broker;
	mqtt_client.evt_cb = mqtt_event_handler;
	mqtt_client.client_id.utf8 = (uint8_t *)CONFIG_T2D_MQTT_CLIENT_ID;
	mqtt_client.client_id.size = strlen(CONFIG_T2D_MQTT_CLIENT_ID);
	mqtt_client.protocol_version = MQTT_VERSION_3_1_1;
	mqtt_client.rx_buf = mqtt_rx_buffer;
	mqtt_client.rx_buf_size = sizeof(mqtt_rx_buffer);
	mqtt_client.tx_buf = mqtt_tx_buffer;
	mqtt_client.tx_buf_size = sizeof(mqtt_tx_buffer);
	mqtt_client.transport.type = MQTT_TRANSPORT_NON_SECURE;

	mqtt_connected = false;
	err = mqtt_connect(&mqtt_client);
	if (err) {
		return err;
	}

	fds[0].fd = mqtt_client.transport.tcp.sock;
	fds[0].events = POLLIN;
	if (poll(fds, ARRAY_SIZE(fds), 5000) <= 0 || mqtt_input(&mqtt_client) || !mqtt_connected) {
		mqtt_abort(&mqtt_client);
		return -ETIMEDOUT;
	}

	publish.message.topic.topic.utf8 = (uint8_t *)topic;
	publish.message.topic.topic.size = strlen(topic);
	publish.message.topic.qos = MQTT_QOS_0_AT_MOST_ONCE;
	publish.message.payload.data = (uint8_t *)url;
	publish.message.payload.len = strlen(url);
	publish.message_id = 1;
	err = mqtt_publish(&mqtt_client, &publish);
	if (!err) {
		LOG_INF("MQTT publish sent to %s", topic);
	}
	(void)mqtt_disconnect(&mqtt_client);

	return err;
}
#endif

int t2d_network_init(void)
{
	struct net_if *iface;

	if (!IS_ENABLED(CONFIG_T2D_WIFI_AUTO_CONNECT)) {
		return 0;
	}

	iface = net_if_get_first_wifi();
	if (!iface) {
		return -ENODEV;
	}

	return net_mgmt(NET_REQUEST_WIFI_CONNECT_STORED, iface, NULL, 0);
}

int t2d_network_send_url(const char *url)
{
	struct t2d_uri uri;
	int err;

	err = t2d_parse_uri(url, &uri);
	if (err) {
		return err;
	}

	err = t2d_storage_save_url(url);
	if (err) {
		return err;
	}

#if defined(CONFIG_T2D_NETWORK_PROTOCOL_HTTP)
	if (strcmp(uri.scheme, "http")) {
		return -EPROTOTYPE;
	}
	return t2d_http_get(&uri, false);
#elif defined(CONFIG_T2D_NETWORK_PROTOCOL_HTTPS)
	if (strcmp(uri.scheme, "https")) {
		return -EPROTOTYPE;
	}
	return t2d_http_get(&uri, true);
#elif defined(CONFIG_T2D_NETWORK_PROTOCOL_MQTT)
	if (strcmp(uri.scheme, "mqtt")) {
		return -EPROTOTYPE;
	}
	return t2d_mqtt_publish(&uri, url);
#else
	return -ENOTSUP;
#endif
}
