#include "net.h"

#include <stdio.h>
#include <string.h>

// Winsock and POSIX sockets are nearly the same. This block holds every difference in names.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>

typedef SOCKET RawSocket;
typedef int IoSize;
typedef int IoResult;

#define BAD_SOCKET        INVALID_SOCKET
#define poll              WSAPoll
#define close_socket      closesocket
#define last_error()      WSAGetLastError()
#define ERR_AGAIN         WSAEWOULDBLOCK
#define ERR_CONNECTING    WSAEWOULDBLOCK
#define ERR_RESET         WSAECONNRESET
#define ERR_ABORTED       WSAECONNABORTED
#define ERR_PIPE          WSAESHUTDOWN
#define ERR_TOO_LONG      WSAEMSGSIZE
#define SEND_FLAGS        0
// On Windows, SO_REUSEADDR would let another program take over our port.
#define LISTEN_OPTION     SO_EXCLUSIVEADDRUSE
// More addresses than a computer usually has. With even more, Windows lists none.
#define OWN_ADDRESSES_MAX 64
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

typedef int RawSocket;
typedef size_t IoSize;
typedef ssize_t IoResult;

#define BAD_SOCKET     (-1)
#define close_socket   close
#define last_error()   errno
#define ERR_AGAIN      EAGAIN
#define ERR_CONNECTING EINPROGRESS
#define ERR_RESET      ECONNRESET
#define ERR_ABORTED    ECONNABORTED
#define ERR_PIPE       EPIPE
#define ERR_TOO_LONG   EMSGSIZE
// Without this, sending on a closed link ends the whole program.
#define SEND_FLAGS     MSG_NOSIGNAL
// Lets the app restart at once on the same port.
#define LISTEN_OPTION  SO_REUSEADDR
#endif

// Winsock takes sizes as int, so one TCP call moves at most this many bytes.
#define IO_MAX ((size_t)1 << 30)

// Limits a size to IO_MAX and turns it into the type the system wants.
static IoSize io_size(size_t size)
{
    return (IoSize)(size < IO_MAX ? size : IO_MAX);
}

// Turns our socket type into the system's own.
static RawSocket raw(NetSocket socket)
{
    return (RawSocket)socket.handle;
}

// Turns our address type into the system's own.
static struct sockaddr_in to_sockaddr(NetAddress address)
{
    struct sockaddr_in result;
    memset(&result, 0, sizeof result);
    result.sin_family = AF_INET;
    result.sin_addr.s_addr = htonl(address.ip);
    result.sin_port = htons(address.port);
    return result;
}

// Turns the system's address type into ours.
static NetAddress from_sockaddr(const struct sockaddr_in *address)
{
    return (NetAddress){ntohl(address->sin_addr.s_addr), ntohs(address->sin_port)};
}

// Turns a system error into our result: ECONNRESET gives NET_CLOSED.
static NetResult result_of(int error)
{
    if (error == ERR_AGAIN) {
        return NET_AGAIN;
    }
    if (error == ERR_RESET || error == ERR_ABORTED || error == ERR_PIPE) {
        return NET_CLOSED;
    }
    return NET_ERROR;
}

// Makes calls on the socket return at once instead of waiting. On Linux, it also keeps the socket
// from programs that we start, such as the browser. They would hold our port after we close.
static bool prepare(RawSocket fd)
{
#ifdef _WIN32
    u_long on = 1;
    return ioctlsocket(fd, (long)FIONBIO, &on) == 0;
#else
    int flags = fcntl(fd, F_GETFL);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0 &&
           fcntl(fd, F_SETFD, FD_CLOEXEC) == 0;
#endif
}

// Switches on one socket option, for example SO_BROADCAST.
static bool set_option(RawSocket fd, int option)
{
    int on = 1;
    return setsockopt(fd, SOL_SOCKET, option, (const char *)&on, sizeof on) == 0;
}

// Makes a TCP socket send small messages at once. Otherwise they can wait 40 ms for more.
static bool set_no_delay(RawSocket fd)
{
    int on = 1;
    return setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, sizeof on) == 0;
}

// Reserves the port for this socket on all networks.
static bool bind_port(RawSocket fd, uint16_t port)
{
    struct sockaddr_in address = to_sockaddr((NetAddress){INADDR_ANY, port});
    return bind(fd, (struct sockaddr *)&address, sizeof address) == 0;
}

// Hands the socket to the caller, or closes it if setting it up failed.
static bool finish_open(RawSocket fd, bool ok, NetSocket *out)
{
    if (!ok) {
        close_socket(fd);
        return false;
    }
    out->handle = (uintptr_t)fd;
    return true;
}

bool net_ip_from_text(const char *text, uint32_t *out)
{
    struct in_addr address;
    if (inet_pton(AF_INET, text, &address) != 1) {
        return false;
    }
    *out = ntohl(address.s_addr);
    return true;
}

NetHiddenIpText net_ip_to_hidden_text(uint32_t ip)
{
    NetHiddenIpText result;
    uint32_t network_order = htonl(ip);
    unsigned char bytes[sizeof network_order];
    memcpy(bytes, &network_order, sizeof bytes);
    (void)snprintf(result.text, sizeof result.text, "%u.%u.•••.•••", bytes[0], bytes[1]);
    return result;
}

bool net_computer_name(char *out, size_t size)
{
    return gethostname(out, (IoSize)size) == 0 && memchr(out, '\0', size) != NULL;
}

// One IPv4 address of this computer. The mask has a 1 for every bit that names the network.
typedef struct {
    uint32_t ip;
    uint32_t mask;
    unsigned long flags;
} OwnAddress;

// Adds the broadcast address of a network, unless it has none or is on the list already.
static size_t add_broadcast(uint32_t *out, size_t count, OwnAddress own)
{
    uint32_t ip = own.ip | ~own.mask;
    // Without room for other devices, as in many VPNs, the result is no broadcast address.
    bool has_broadcast = (own.flags & IFF_UP) != 0 && (own.flags & IFF_BROADCAST) != 0 &&
                         ~own.mask > 1;
    for (size_t i = 0; i < count; i++) {
        has_broadcast = has_broadcast && out[i] != ip;
    }
    if (has_broadcast) {
        out[count++] = ip;
    }
    return count;
}

size_t net_broadcast_ips(uint32_t *out, size_t max)
{
    size_t count = 0;
#ifdef _WIN32
    INTERFACE_INFO found[OWN_ADDRESSES_MAX];
    DWORD size = 0;
    RawSocket fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd == BAD_SOCKET) {
        return 0;
    }
    if (WSAIoctl(fd, SIO_GET_INTERFACE_LIST, NULL, 0, found, sizeof found, &size, NULL, NULL) !=
        0) {
        size = 0;
    }
    close_socket(fd);
    for (size_t i = 0; i < size / sizeof found[0] && count < max; i++) {
        count = add_broadcast(out, count,
                              (OwnAddress){
                                  .ip = from_sockaddr(&found[i].iiAddress.AddressIn).ip,
                                  .mask = from_sockaddr(&found[i].iiNetmask.AddressIn).ip,
                                  .flags = found[i].iiFlags,
                              });
    }
#else
    struct ifaddrs *found;
    if (getifaddrs(&found) != 0) {
        return 0;
    }
    for (struct ifaddrs *item = found; item != NULL && count < max; item = item->ifa_next) {
        if (item->ifa_addr != NULL && item->ifa_addr->sa_family == AF_INET &&
            item->ifa_netmask != NULL) {
            struct sockaddr_in ip;
            struct sockaddr_in mask;
            memcpy(&ip, item->ifa_addr, sizeof ip);
            memcpy(&mask, item->ifa_netmask, sizeof mask);
            count = add_broadcast(out, count,
                                  (OwnAddress){
                                      .ip = from_sockaddr(&ip).ip,
                                      .mask = from_sockaddr(&mask).ip,
                                      .flags = item->ifa_flags,
                                  });
        }
    }
    freeifaddrs(found);
#endif
    return count;
}

bool net_start(void)
{
#ifdef _WIN32
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
#else
    return true;
#endif
}

void net_stop(void)
{
#ifdef _WIN32
    WSACleanup();
#endif
}

bool net_udp_open(uint16_t port, NetSocket *out)
{
    RawSocket fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd == BAD_SOCKET) {
        return false;
    }
    bool ok = prepare(fd) && set_option(fd, SO_BROADCAST) && bind_port(fd, port);
    return finish_open(fd, ok, out);
}

bool net_tcp_listen(uint16_t port, NetSocket *out)
{
    RawSocket fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == BAD_SOCKET) {
        return false;
    }
    bool ok = prepare(fd) && set_option(fd, LISTEN_OPTION) && bind_port(fd, port) &&
              listen(fd, SOMAXCONN) == 0;
    return finish_open(fd, ok, out);
}

bool net_local_address(NetSocket socket, NetAddress *out)
{
    struct sockaddr_in address;
    socklen_t length = sizeof address;
    if (getsockname(raw(socket), (struct sockaddr *)&address, &length) != 0) {
        return false;
    }
    *out = from_sockaddr(&address);
    return true;
}

void net_close(NetSocket socket)
{
    close_socket(raw(socket));
}

NetResult net_udp_send(NetSocket socket, const NetDatagram *datagram)
{
    if (datagram->size > sizeof datagram->data) {
        return NET_ERROR;
    }
    struct sockaddr_in address = to_sockaddr(datagram->address);
    IoResult count = sendto(raw(socket), (const char *)datagram->data, (IoSize)datagram->size, 0,
                            (struct sockaddr *)&address, sizeof address);
    return count < 0 ? result_of(last_error()) : NET_OK;
}

NetResult net_udp_receive(NetSocket socket, NetDatagram *out)
{
    struct sockaddr_in address;
    socklen_t length = sizeof address;
    IoResult count = recvfrom(raw(socket), (char *)out->data, sizeof out->data, 0,
                              (struct sockaddr *)&address, &length);
    int error = count < 0 ? last_error() : 0;
    // Only Windows reports this: an earlier send found nobody. This socket still works.
    if (error == ERR_RESET) {
        return NET_AGAIN;
    }
    // Windows reports a cut datagram as an error. Linux does not.
    if (error != 0 && error != ERR_TOO_LONG) {
        return result_of(error);
    }
    out->address = from_sockaddr(&address);
    out->size = error == ERR_TOO_LONG ? sizeof out->data : (size_t)count;
    return NET_OK;
}

NetResult net_tcp_accept(NetSocket listener, NetSocket *out, NetAddress *from)
{
    struct sockaddr_in address;
    socklen_t length = sizeof address;
    RawSocket fd = accept(raw(listener), (struct sockaddr *)&address, &length);
    if (fd == BAD_SOCKET) {
        NetResult result = result_of(last_error());
        // The caller gave up before we accepted. The listener still works.
        return result == NET_CLOSED ? NET_AGAIN : result;
    }
    *from = from_sockaddr(&address);
    return finish_open(fd, prepare(fd) && set_no_delay(fd), out) ? NET_OK : NET_ERROR;
}

bool net_tcp_connect(NetAddress to, NetSocket *out)
{
    RawSocket fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == BAD_SOCKET) {
        return false;
    }
    struct sockaddr_in address = to_sockaddr(to);
    bool ok = prepare(fd) && set_no_delay(fd) &&
              (connect(fd, (struct sockaddr *)&address, sizeof address) == 0 ||
               last_error() == ERR_CONNECTING);
    return finish_open(fd, ok, out);
}

NetResult net_tcp_connect_result(NetSocket socket)
{
    // Only waiting tells that it is open. Windows gives the peer address even before that.
    NetWaitItem item = {.socket = socket, .want_write = true};
    net_wait(&item, 1, 0);
    int error = 0;
    socklen_t length = sizeof error;
    if (getsockopt(raw(socket), SOL_SOCKET, SO_ERROR, (char *)&error, &length) != 0 || error != 0) {
        return NET_ERROR;
    }
    return item.can_write ? NET_OK : NET_AGAIN;
}

NetResult net_tcp_send(NetSocket socket, NetOutput *output)
{
    if (output->sent >= output->size) {
        return NET_OK;
    }
    const char *rest = (const char *)output->data + output->sent;
    IoResult count = send(raw(socket), rest, io_size(output->size - output->sent), SEND_FLAGS);
    if (count < 0) {
        return result_of(last_error());
    }
    output->sent += (size_t)count;
    return NET_OK;
}

NetResult net_tcp_receive(NetSocket socket, NetInput *input)
{
    // Without room, recv returns 0, which would look like a closed link.
    if (input->received >= input->size) {
        return NET_OK;
    }
    char *room = (char *)input->data + input->received;
    IoResult count = recv(raw(socket), room, io_size(input->size - input->received), 0);
    if (count < 0) {
        return result_of(last_error());
    }
    input->received += (size_t)count;
    return count == 0 ? NET_CLOSED : NET_OK;
}

// Turns what the caller wants to wait for into the system's own type.
static struct pollfd to_pollfd(const NetWaitItem *item)
{
    struct pollfd result = {.fd = raw(item->socket)};
    if (item->want_read) {
        result.events |= POLLIN;
    }
    if (item->want_write) {
        result.events |= POLLOUT;
    }
    return result;
}

// Writes what the system found into the item: POLLIN sets can_read.
static void save_ready(NetWaitItem *item, int found)
{
    bool failed = (found & (POLLERR | POLLHUP | POLLNVAL)) != 0;
    item->can_read = item->want_read && (failed || (found & POLLIN) != 0);
    item->can_write = item->want_write && (failed || (found & POLLOUT) != 0);
}

bool net_wait(NetWaitItem *items, size_t count, int timeout_ms)
{
    if (count > NET_WAIT_MAX) {
        return false;
    }
    struct pollfd fds[NET_WAIT_MAX] = {0};
    for (size_t i = 0; i < count; i++) {
        fds[i] = to_pollfd(&items[i]);
    }
    bool ready = poll(fds, (unsigned)count, timeout_ms) > 0;
    for (size_t i = 0; i < count; i++) {
        save_ready(&items[i], ready ? fds[i].revents : 0);
    }
    return ready;
}
