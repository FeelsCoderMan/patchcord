#include "platform/clock.h"
#include "platform/web_lookup.h"
#include "tcp_pair.h"

#include <pthread.h> // On Windows, nanosleep comes with it.
#include <stdio.h>
#include <string.h>
#include <time.h>

#define REQUEST_SIZE 2048

typedef struct {
    NetSocket listener;
    char url[64];
} Server;

static Server open_server(void)
{
    Server server;
    NetAddress address;
    CHECK(net_tcp_listen(0, &server.listener));
    CHECK(net_local_address(server.listener, &address));
    (void)snprintf(server.url, sizeof server.url, "http://127.0.0.1:%d/latest", address.port);
    return server;
}

static WebLookupState wait_for_state(const WebLookup *lookup)
{
    int64_t end = clock_now_ms() + 20000;
    while (web_lookup_state(lookup) == WEB_LOOKUP_RUNNING) {
        CHECK(clock_now_ms() < end);
        nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    }
    return web_lookup_state(lookup);
}

// Reads one request and gives this answer.
static void answer(const Server *server, const char *text)
{
    NetSocket client;
    NetAddress from;
    wait_ready(server->listener, false);
    CHECK(net_tcp_accept(server->listener, &client, &from) == NET_OK);
    char request[REQUEST_SIZE] = "";
    NetInput input = {.data = request, .size = sizeof request - 1};
    while (strstr(request, "\r\n\r\n") == NULL) {
        wait_ready(client, false);
        NetResult result = net_tcp_receive(client, &input);
        CHECK(result == NET_OK || result == NET_AGAIN);
    }
    CHECK(strncmp(request, "HEAD /latest HTTP/1.1\r\n", 23) == 0);
    CHECK(strstr(request, "User-Agent: " WEB_USER_AGENT "\r\n") != NULL);
    NetOutput output = {.data = text, .size = strlen(text)};
    CHECK(net_tcp_send(client, &output) == NET_OK && output.sent == output.size);
    net_close(client);
}

static void check_answer(const char *text, const char *target)
{
    Server server = open_server();
    WebLookup *lookup = web_lookup_start(server.url);
    CHECK(lookup != NULL);
    answer(&server, text);
    CHECK(wait_for_state(lookup) == (target != NULL ? WEB_LOOKUP_DONE : WEB_LOOKUP_FAILED));
    CHECK(target == NULL || strcmp(web_lookup_target(lookup), target) == 0);
    web_lookup_stop(lookup);
    net_close(server.listener);
}

static void test_answers(void)
{
#define END "Content-Length: 0\r\nConnection: close\r\n\r\n"
    check_answer("HTTP/1.1 302 Found\r\nLocation: https://example.com/tag/v1.0.1\r\n" END,
                 "https://example.com/tag/v1.0.1");
    check_answer("HTTP/1.1 404 Not Found\r\n" END, NULL);
    check_answer("HTTP/1.1 200 OK\r\n" END, NULL);

    char text[2 * WEB_TARGET_SIZE + 128] = "HTTP/1.1 302 Found\r\nLocation: https://example.com/";
    size_t size = strlen(text);
    memset(text + size, 'a', WEB_TARGET_SIZE);
    memcpy(text + size + WEB_TARGET_SIZE, "\r\n" END, sizeof("\r\n" END));
    check_answer(text, NULL); // Too long.
}

static void test_no_server(void)
{
    Server server = open_server();
    net_close(server.listener);
    WebLookup *lookup = web_lookup_start(server.url);
    CHECK(lookup != NULL && wait_for_state(lookup) == WEB_LOOKUP_FAILED);
    web_lookup_stop(lookup);
}

// The user closes Patchcord while the server says nothing.
static void test_stop(void)
{
    static Server server; // On Windows, the thread may still read the address.
    server = open_server();
    WebLookup *lookup = web_lookup_start(server.url);
    CHECK(lookup != NULL);
    wait_ready(server.listener, false);
    int64_t start = clock_now_ms();
    web_lookup_stop(lookup);
    CHECK(clock_now_ms() - start < 2000);
    net_close(server.listener);
    web_lookup_stop(NULL);
}

int main(void)
{
    CHECK(net_start());
    test_answers();
    test_no_server();
    test_stop();
    net_stop();
    return 0;
}
