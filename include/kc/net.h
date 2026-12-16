#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Results besides kc.h's: the other failures are -errno from the socket service.
enum {
    KC_NET_PENDING = 1,       // kc_net_connect: still connecting, wait for KC_NET_WRITE
    KC_NET_EAGAIN = -35,      // would block: nothing to read, no room to write, not ready yet
    KC_NET_ENOINIT = -100,    // kc_net_init did not succeed
    KC_NET_ELOOKUP = -101,    // the host name did not resolve
};

// kc_net_poll and kc_net_select events; the result is the ready ones
enum {
    KC_NET_READ = 0x1,
    KC_NET_WRITE = 0x2,
};

#define KC_NET_POOL_MIN 0xa0000

// Starts the network and socket services. pool is the socket service's memory for the rest of the process: 4 KiB
// aligned, size a multiple of 4 KiB and at least KC_NET_POOL_MIN. The first successful call wins; later calls return
// KC_OK without using their pool. Returns KC_OK, KC_EARGS or KC_NET_ENOINIT. Any thread.
KC_API int kc_net_init(void *pool, uint32_t size);
// Asks the system for a network connection, as a game does before going online. wait blocks until it is decided,
// so never wait on a game thread. Without an accepted request the console has no network. Any thread.
KC_API int kc_net_request(bool wait);
// Whether the request was accepted and the connection is up. Any thread.
KC_API bool kc_net_available(void);
// Gives the connection back. Any thread.
KC_API void kc_net_release(void);

// The calls below return KC_NET_ENOINIT until kc_net_init has succeeded.
// Resolves a host name to an IPv4 address in network byte order. A dotted address is read as it is; a name blocks until
// the resolver answers. Any thread.
KC_API int kc_net_lookup(const char *host, uint32_t *ipv4);

// A new TCP socket in non-blocking mode: its descriptor (0 or more), or a negative error. Any thread.
KC_API int kc_net_tcp(void);
// Starts connecting fd to ipv4 (network byte order) on port (host order). KC_OK once connected, KC_NET_PENDING while
// connecting (poll for KC_NET_WRITE, then call kc_net_connect_result), or a negative error. Any thread.
KC_API int kc_net_connect(int fd, uint32_t ipv4, uint16_t port);
// The outcome of a connect that was pending: KC_OK, or the negative error it failed with. Any thread.
KC_API int kc_net_connect_result(int fd);
// Bytes sent (possibly fewer than size), KC_NET_EAGAIN, or a negative error. Any thread.
KC_API int kc_net_send(int fd, const void *buf, uint32_t size);
// Bytes received, 0 once the peer has closed, KC_NET_EAGAIN, or a negative error. Any thread.
KC_API int kc_net_recv(int fd, void *buf, uint32_t size);
// Waits up to timeout_ms (negative waits forever) for the KC_NET_ events on fd. Returns the ready events, 0 on timeout,
// or a negative error. Any thread.
KC_API int kc_net_poll(int fd, uint32_t events, int timeout_ms);
// The same through select, for descriptors below 1024. Any thread.
KC_API int kc_net_select(int fd, uint32_t events, int timeout_ms);
KC_API void kc_net_close(int fd);

#ifdef __cplusplus
}
#endif
