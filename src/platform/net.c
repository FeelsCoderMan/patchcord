#include "net.h"

#include <string.h>

// Winsock and POSIX sockets are nearly the same. This block holds every difference in names.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>

typedef SOCKET RawSocket;
typedef int IoSize;
typedef int IoResult;

#define BAD_SOCKET     INVALID_SOCKET
#define poll           WSAPoll
#define close_socket   closesocket
#define last_error()   WSAGetLastError()
#define ERR_AGAIN      WSAEWOULDBLOCK
#define ERR_RESET      WSAECONNRESET
#define ERR_TOO_LONG   WSAEMSGSIZE
#else
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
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
#define ERR_RESET      ECONNRESET
#define ERR_TOO_LONG   EMSGSIZE
#endif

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
    if (error == ERR_RESET) {
        return NET_CLOSED;
    }
    return NET_ERROR;
}

// Makes calls on the socket return at once instead of waiting.
static bool set_nonblocking(RawSocket fd)
{
#ifdef _WIN32
    u_long on = 1;
    return ioctlsocket(fd, (long)FIONBIO, &on) == 0;
#else
    int flags = fcntl(fd, F_GETFL);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

// Switches on one socket option, for example SO_BROADCAST.
static bool set_option(RawSocket fd, int option)
{
    int on = 1;
    return setsockopt(fd, SOL_SOCKET, option, (const char *)&on, sizeof on) == 0;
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
    bool ok = set_nonblocking(fd) && set_option(fd, SO_BROADCAST) && bind_port(fd, port);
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
