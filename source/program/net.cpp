#include <atomic>

#include "core.hpp"
#include "kc/net.h"

struct sockaddr;

// addrinfo in musl's field order
struct addrinfo {
    int ai_flags;
    int ai_family;
    int ai_socktype;
    int ai_protocol;
    uint32_t ai_addrlen;
    sockaddr* ai_addr;
    char* ai_canonname;
    addrinfo* ai_next;
};

namespace nn::socket {
    enum Family : int { Family_Inet = 2 };
    enum Type : int { Type_Stream = 1 };
    enum Protocol : int { Protocol_Tcp = 6 };
    enum MsgFlag : int { MsgFlag_None = 0 };

    struct SockAddr;
    struct PollFd {
        int32_t fd;
        int16_t events;
        int16_t revents;
    };
    struct FdSet {
        uint64_t bits[16];
    };
    struct TimeVal {
        int64_t sec;
        int64_t usec;
    };

    int Initialize(void* pool, size_t poolSize, size_t allocPoolSize, int concurrency);
    int Socket(Family family, Type type, Protocol protocol);
    int Connect(int fd, const SockAddr* addr, uint32_t len);
    long Send(int fd, const void* buf, size_t size, MsgFlag flags);
    long Recv(int fd, void* buf, size_t size, MsgFlag flags);
    int Poll(PollFd* fds, size_t count, int timeoutMs);
    int Select(int nfds, FdSet* read, FdSet* write, FdSet* except, TimeVal* timeout);
    int Close(int fd);
    int GetAddrInfo(const char* node, const char* service, const addrinfo* hints, addrinfo** res);
    void FreeAddrInfo(addrinfo* res);
    int GetLastErrno();
    int Fcntl(int fd, int cmd, ...);
    int GetSockOpt(int fd, int level, int option, void* value, uint32_t* len);
}

namespace nn::nifm {
    uint32_t Initialize();
    void SubmitNetworkRequest();
    void SubmitNetworkRequestAndWait();
    void CancelNetworkRequest();
    bool IsNetworkAvailable();
}

namespace kc {
namespace {
    constexpr size_t Page = 0x1000;
    constexpr int NetConcurrency = 4;
    constexpr int NetFdSetSize = 1024;

    // Horizon's bsd service returns FreeBSD errno values
    constexpr int EAgain = 35;
    constexpr int EInProgress = 36;
    constexpr int FSetFl = 4;
    constexpr int ONonBlock = 0x4;
    constexpr int SolSocket = 0xffff;
    constexpr int SoError = 0x1007;
    constexpr int16_t PollIn = 0x1, PollOut = 0x4, PollErr = 0x8, PollHup = 0x10;
    constexpr uint16_t AfInet = 2;

    struct SockAddrIn {
        uint8_t len;
        uint8_t family;
        uint16_t port;
        uint32_t addr;
        char zero[8];
    };

    enum { InitIdle, InitBusy, InitDone };
    constinit std::atomic<int> netInit{InitIdle};

    int Fail() { return -nn::socket::GetLastErrno(); }

    bool Ready() { return netInit.load(std::memory_order_acquire) == InitDone; }

    // a quarter of the pool goes to the service's own allocator, as the SDK's default config does
    int Init(void* pool, size_t size) {
        int idle = InitIdle;
        if (netInit.compare_exchange_strong(idle, InitBusy)) {
            const bool ok = nn::nifm::Initialize() == 0 && nn::socket::Initialize(pool, size, (size / 4) & ~(Page - 1), NetConcurrency) == 0;
            netInit.store(ok ? InitDone : InitIdle, std::memory_order_release);
        }
        return netInit.load(std::memory_order_acquire) == InitDone ? static_cast<int>(KC_OK) : static_cast<int>(KC_NET_ENOINIT);
    }

    // a dotted IPv4 address, in network order; anything else goes to the resolver
    bool Dotted(const char* s, uint32_t* out) {
        uint32_t ip = 0;
        for (int part = 0; part < 4; part++) {
            if (part && *s++ != '.') return false;
            if (*s < '0' || *s > '9') return false;
            uint32_t v = 0;
            for (int digits = 0; *s >= '0' && *s <= '9'; digits++) {
                if (digits == 3) return false;
                v = v * 10 + uint32_t(*s++ - '0');
            }
            if (v > 255) return false;
            ip |= v << (8 * part);
        }
        if (*s) return false;
        *out = ip;
        return true;
    }

    int Lookup(const char* host, uint32_t* ipv4) {
        if (Dotted(host, ipv4)) return KC_OK;
        addrinfo hints{};
        hints.ai_family = AfInet;
        hints.ai_socktype = static_cast<int>(nn::socket::Type_Stream);
        addrinfo* res = nullptr;
        if (nn::socket::GetAddrInfo(host, nullptr, &hints, &res) != 0 || !res) return KC_NET_ELOOKUP;
        int r = KC_NET_ELOOKUP;
        for (addrinfo* a = res; a; a = a->ai_next) {
            if (a->ai_family != AfInet || !a->ai_addr || a->ai_addrlen < sizeof(SockAddrIn)) continue;
            *ipv4 = reinterpret_cast<SockAddrIn*>(a->ai_addr)->addr;
            r = KC_OK;
            break;
        }
        nn::socket::FreeAddrInfo(res);
        return r;
    }

    int Connect(int fd, uint32_t ipv4, uint16_t port) {
        SockAddrIn a{};
        a.len = sizeof(a);
        a.family = AfInet;
        a.port = __builtin_bswap16(port);
        a.addr = ipv4;
        if (nn::socket::Connect(fd, reinterpret_cast<nn::socket::SockAddr*>(&a), sizeof(a)) == 0) return KC_OK;
        const int e = nn::socket::GetLastErrno();
        return e == EInProgress ? KC_NET_PENDING : -e;
    }

    int ConnectResult(int fd) {
        int err = 0;
        uint32_t len = sizeof(err);
        if (nn::socket::GetSockOpt(fd, SolSocket, SoError, &err, &len) != 0) return Fail();
        return err ? -err : KC_OK;
    }

    int Transfer(long n) { return n >= 0 ? static_cast<int>(n) : Fail(); }

    int16_t ToPoll(uint32_t events) {
        return static_cast<int16_t>(((events & KC_NET_READ) ? PollIn : 0) | ((events & KC_NET_WRITE) ? PollOut : 0));
    }

    uint32_t FromPoll(int16_t revents) {
        uint32_t r = 0;
        if (revents & (PollIn | PollErr | PollHup)) r |= KC_NET_READ;
        if (revents & (PollOut | PollErr | PollHup)) r |= KC_NET_WRITE;
        return r;
    }

    int Poll(int fd, uint32_t events, int timeoutMs) {
        nn::socket::PollFd p{};
        p.fd = fd;
        p.events = ToPoll(events);
        const int n = nn::socket::Poll(&p, 1, timeoutMs);
        if (n < 0) return Fail();
        return n == 0 ? 0 : static_cast<int>(FromPoll(p.revents));
    }

    int Select(int fd, uint32_t events, int timeoutMs) {
        nn::socket::FdSet rd{}, wr{};
        nn::socket::TimeVal tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        const uint64_t bit = 1ull << (fd & 63);
        nn::socket::FdSet* r = (events & KC_NET_READ) ? &rd : nullptr;
        nn::socket::FdSet* w = (events & KC_NET_WRITE) ? &wr : nullptr;
        if (r) r->bits[fd >> 6] |= bit;
        if (w) w->bits[fd >> 6] |= bit;
        const int n = nn::socket::Select(fd + 1, r, w, nullptr, timeoutMs < 0 ? nullptr : &tv);
        if (n < 0) return Fail();
        uint32_t ready = 0;
        if (r && (rd.bits[fd >> 6] & bit)) ready |= KC_NET_READ;
        if (w && (wr.bits[fd >> 6] & bit)) ready |= KC_NET_WRITE;
        return static_cast<int>(ready);
    }
}
}

int kc_net_init(void* pool, uint32_t size) {
    if (!pool || (reinterpret_cast<uintptr_t>(pool) & (kc::Page - 1)) || (size & (kc::Page - 1)) || size < KC_NET_POOL_MIN) return KC_EARGS;
    return kc::Init(pool, size);
}

int kc_net_request(bool wait) {
    if (!kc::Ready()) return KC_NET_ENOINIT;
    if (wait) nn::nifm::SubmitNetworkRequestAndWait();
    else nn::nifm::SubmitNetworkRequest();
    return KC_OK;
}

bool kc_net_available(void) { return kc::Ready() && nn::nifm::IsNetworkAvailable(); }

void kc_net_release(void) {
    if (kc::Ready()) nn::nifm::CancelNetworkRequest();
}

int kc_net_lookup(const char* host, uint32_t* ipv4) {
    if (!host || !ipv4) return KC_EARGS;
    if (!kc::Ready()) return KC_NET_ENOINIT;
    return kc::Lookup(host, ipv4);
}

int kc_net_tcp(void) {
    if (!kc::Ready()) return KC_NET_ENOINIT;
    const int fd = nn::socket::Socket(nn::socket::Family_Inet, nn::socket::Type_Stream, nn::socket::Protocol_Tcp);
    if (fd < 0) return kc::Fail();
    if (nn::socket::Fcntl(fd, kc::FSetFl, kc::ONonBlock) < 0) {
        const int e = kc::Fail();
        nn::socket::Close(fd);
        return e;
    }
    return fd;
}

int kc_net_connect(int fd, uint32_t ipv4, uint16_t port) {
    if (fd < 0) return KC_EARGS;
    if (!kc::Ready()) return KC_NET_ENOINIT;
    return kc::Connect(fd, ipv4, port);
}

int kc_net_connect_result(int fd) {
    if (fd < 0) return KC_EARGS;
    if (!kc::Ready()) return KC_NET_ENOINIT;
    return kc::ConnectResult(fd);
}

int kc_net_send(int fd, const void* buf, uint32_t size) {
    if (fd < 0 || (!buf && size)) return KC_EARGS;
    if (!kc::Ready()) return KC_NET_ENOINIT;
    if (!size) return 0;
    return kc::Transfer(nn::socket::Send(fd, buf, size, nn::socket::MsgFlag_None));
}

int kc_net_recv(int fd, void* buf, uint32_t size) {
    if (fd < 0 || (!buf && size)) return KC_EARGS;
    if (!kc::Ready()) return KC_NET_ENOINIT;
    if (!size) return 0;
    return kc::Transfer(nn::socket::Recv(fd, buf, size, nn::socket::MsgFlag_None));
}

int kc_net_poll(int fd, uint32_t events, int timeout_ms) {
    if (fd < 0 || (events & ~(KC_NET_READ | KC_NET_WRITE))) return KC_EARGS;
    if (!kc::Ready()) return KC_NET_ENOINIT;
    return kc::Poll(fd, events, timeout_ms);
}

int kc_net_select(int fd, uint32_t events, int timeout_ms) {
    if (fd < 0 || fd >= kc::NetFdSetSize || (events & ~(KC_NET_READ | KC_NET_WRITE))) return KC_EARGS;
    if (!kc::Ready()) return KC_NET_ENOINIT;
    return kc::Select(fd, events, timeout_ms);
}

void kc_net_close(int fd) {
    if (fd >= 0 && kc::Ready()) nn::socket::Close(fd);
}
