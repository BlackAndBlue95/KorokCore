#include <array>
#include <atomic>
#include <cstring>
#include <utility>

#include "core.hpp"

namespace kc {
namespace {
    constexpr size_t MaxInterfaces = 32, MaxListeners = 64, QueueSize = 256;

    struct Interface {
        const char* name;
        void* iface;
    };

    struct Listener {
        const char* name;
        kc_message_fn fn;
        void* user;
    };

    constinit Interface interfaces[MaxInterfaces];
    constinit size_t interfaceCount;
    constinit Listener listeners[MaxListeners];
    constinit size_t listenerCount;

    // a bounded queue with many producers and one consumer, the frame job: each cell's seq says whose turn it is
    struct Cell {
        std::atomic<uint32_t> seq;
        kc_fn fn;
        void* user;
    };
    static_assert((QueueSize & (QueueSize - 1)) == 0);

    template <size_t... I> constexpr std::array<Cell, sizeof...(I)> Cells(std::index_sequence<I...>) {
        return {{{I, nullptr, nullptr}...}};
    }

    constinit std::array<Cell, QueueSize> cells = Cells(std::make_index_sequence<QueueSize>());
    constinit std::atomic<uint32_t> head;
    constinit uint32_t tail;
}

// only what was queued before the drain, so a task that queues itself runs once a frame
void RunTasks() {
    const uint32_t end = head.load(std::memory_order_acquire);
    while (tail != end) {
        Cell& c = cells[tail & (QueueSize - 1)];
        if (c.seq.load(std::memory_order_acquire) != tail + 1) return;
        const kc_fn fn = c.fn;
        void* user = c.user;
        c.seq.store(tail + QueueSize, std::memory_order_release);
        tail++;
        fn(user);
    }
}
}

int kc_publish(kc_plugin* p, const char* name, void* iface) {
    if (!p || !name || !iface) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    if (kc_find(name)) return KC_ECONFLICT;
    if (kc::interfaceCount == kc::MaxInterfaces) return KC_EFULL;
    kc::interfaces[kc::interfaceCount++] = {name, iface};
    return KC_OK;
}

void* kc_find(const char* name) {
    for (size_t i = 0; name && i < kc::interfaceCount; i++)
        if (!strcmp(kc::interfaces[i].name, name)) return kc::interfaces[i].iface;
    return nullptr;
}

int kc_listen(kc_plugin* p, const char* name, kc_message_fn fn, void* user) {
    if (!p || !name || !fn) return KC_EARGS;
    if (kc::Closed()) return KC_ECLOSED;
    if (kc::listenerCount == kc::MaxListeners) return KC_EFULL;
    kc::listeners[kc::listenerCount++] = {name, fn, user};
    return KC_OK;
}

int kc_send(kc_plugin* p, const char* name, const void* data, uint32_t size) {
    if (!p || !name) return KC_EARGS;
    int n = 0;
    for (size_t i = 0; i < kc::listenerCount; i++) {
        const kc::Listener& l = kc::listeners[i];
        if (strcmp(l.name, name)) continue;
        l.fn(p->name, data, size, l.user);
        n++;
    }
    return n;
}

int kc_task(kc_fn fn, void* user) {
    if (!fn) return KC_EARGS;
    uint32_t pos = kc::head.load(std::memory_order_relaxed);
    for (;;) {
        kc::Cell& c = kc::cells[pos & (kc::QueueSize - 1)];
        const int32_t d = static_cast<int32_t>(c.seq.load(std::memory_order_acquire) - pos);
        if (d < 0) return KC_EFULL;
        if (d > 0) {
            pos = kc::head.load(std::memory_order_relaxed);
            continue;
        }
        if (kc::head.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
            c.fn = fn;
            c.user = user;
            c.seq.store(pos + 1, std::memory_order_release);
            return KC_OK;
        }
    }
}
