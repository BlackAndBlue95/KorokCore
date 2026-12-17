// What every plugin links: its module name and object, the init nn::ro calls, malloc on the game's heap, and newlib's
// system calls and locks. plugin.mk sets KC_PLUGIN_NAME.
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <reent.h>
#include <sys/lock.h>
#include <sys/stat.h>

#include <kc.h>

namespace nn::os {
    struct MutexType {
        uint8_t state;
        bool recursive;
        int32_t level;
        int32_t nest;
        void* owner;
        uint32_t section;
    };
    static_assert(sizeof(MutexType) == 0x20);

    void InitializeMutex(MutexType* m, bool recursive, int level);
    void FinalizeMutex(MutexType* m);
    void LockMutex(MutexType* m);
    bool TryLockMutex(MutexType* m);
    void UnlockMutex(MutexType* m);
}

struct __lock {
    nn::os::MutexType mutex;
};

namespace {
    constexpr int NameLength = sizeof(KC_PLUGIN_NAME) - 1;

    struct ModuleName {
        int unknown;
        int length;
        char name[NameLength + 1];
    };

    // what a block from kc_alloc starts with, in the 16 bytes before the pointer malloc hands out
    struct Head {
        void* base;
        size_t size;
    };
    static_assert(sizeof(Head) == 16);

    void* Take(size_t size, size_t align) {
        if (align < sizeof(Head)) align = sizeof(Head);
        if (align & (align - 1) || size > SIZE_MAX - align) return nullptr;
        char* base = static_cast<char*>(kc_alloc(size + align, align));
        if (!base) return nullptr;
        char* p = base + align;
        reinterpret_cast<Head*>(p)[-1] = {base, size};
        return p;
    }

    const Head& HeadOf(void* p) { return static_cast<Head*>(p)[-1]; }

    // the SDK's static mutex initializer: marked initialized, nobody holding it
    constexpr __lock Lock(bool recursive) { return {{1, recursive, 0, 0, nullptr, 0}}; }

    void Init(_LOCK_T* lock, bool recursive) {
        auto* l = static_cast<__lock*>(malloc(sizeof(__lock)));
        if (l) nn::os::InitializeMutex(&l->mutex, recursive, 0);
        *lock = l;
    }

    void Close(_LOCK_T lock) {
        if (!lock) return;
        nn::os::FinalizeMutex(&lock->mutex);
        free(lock);
    }
}

extern "C" {
__attribute__((section(".nx-module-name"), used)) const ModuleName s_ModuleName = {0, NameLength, KC_PLUGIN_NAME};

// nn::ro writes the loaded module's rtld object here
alignas(16) unsigned char __nx_module_runtime[0xd0];

void* __dso_handle = &__dso_handle;

extern void (*__preinit_array_start[])(void) __attribute__((weak));
extern void (*__preinit_array_end[])(void) __attribute__((weak));
extern void (*__init_array_start[])(void) __attribute__((weak));
extern void (*__init_array_end[])(void) __attribute__((weak));

// DT_INIT: nn::ro calls it once the module is relocated, before KorokCore calls kc_plugin_main
void __plugin_init() {
    for (auto* f = __preinit_array_start; f != __preinit_array_end; f++) (*f)();
    for (auto* f = __init_array_start; f != __init_array_end; f++) (*f)();
}

// newlib's malloc family, on the game's heap: malloc, printf and the rest of the C library come through these
void* _malloc_r(_reent* r, size_t size) {
    void* p = Take(size, 0);
    if (!p) r->_errno = ENOMEM;
    return p;
}

void* _memalign_r(_reent* r, size_t align, size_t size) {
    void* p = Take(size, align);
    if (!p) r->_errno = ENOMEM;
    return p;
}

void* _calloc_r(_reent* r, size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) {
        r->_errno = ENOMEM;
        return nullptr;
    }
    void* p = _malloc_r(r, count * size);
    if (p) memset(p, 0, count * size);
    return p;
}

void _free_r(_reent*, void* p) {
    if (p) kc_free(HeadOf(p).base);
}

void* _realloc_r(_reent* r, void* p, size_t size) {
    if (!p) return _malloc_r(r, size);
    if (!size) {
        _free_r(r, p);
        return nullptr;
    }
    const size_t old = HeadOf(p).size;
    if (size <= old) return p;
    void* q = _malloc_r(r, size);
    if (!q) return nullptr;
    memcpy(q, p, old);
    _free_r(r, p);
    return q;
}

size_t _malloc_usable_size_r(_reent*, void* p) { return p ? HeadOf(p).size : 0; }

// no files or processes: KorokCore's API reads and writes the plugin's files
int _close(int) { errno = ENOSYS; return -1; }
int _fstat(int, struct stat*) { errno = ENOSYS; return -1; }
int _isatty(int) { return 0; }
int _lseek(int, int, int) { errno = ENOSYS; return -1; }
int _read(int, void*, size_t) { errno = ENOSYS; return -1; }
int _write(int, const void*, size_t) { errno = ENOSYS; return -1; }
int _getpid() { return 1; }
int _kill(int, int) { errno = ENOSYS; return -1; }
void _exit(int) {
    for (;;) __builtin_trap();
}

// newlib's locks, on the SDK's mutexes: KorokCore calls plugins from many game threads
__lock __lock___malloc_recursive_mutex = Lock(true);
__lock __lock___sfp_recursive_mutex = Lock(true);
__lock __lock___atexit_recursive_mutex = Lock(true);
__lock __lock___env_recursive_mutex = Lock(true);
__lock __lock___at_quick_exit_mutex = Lock(false);
__lock __lock___tz_mutex = Lock(false);
__lock __lock___dd_hash_mutex = Lock(false);
__lock __lock___arc4random_mutex = Lock(false);

void __retarget_lock_init(_LOCK_T* lock) { Init(lock, false); }
void __retarget_lock_init_recursive(_LOCK_T* lock) { Init(lock, true); }
void __retarget_lock_close(_LOCK_T lock) { Close(lock); }
void __retarget_lock_close_recursive(_LOCK_T lock) { Close(lock); }
void __retarget_lock_acquire(_LOCK_T lock) { if (lock) nn::os::LockMutex(&lock->mutex); }
void __retarget_lock_acquire_recursive(_LOCK_T lock) { if (lock) nn::os::LockMutex(&lock->mutex); }
// 0 once it holds the lock, as pthread_mutex_trylock
int __retarget_lock_try_acquire(_LOCK_T lock) { return lock && !nn::os::TryLockMutex(&lock->mutex); }
int __retarget_lock_try_acquire_recursive(_LOCK_T lock) { return lock && !nn::os::TryLockMutex(&lock->mutex); }
void __retarget_lock_release(_LOCK_T lock) { if (lock) nn::os::UnlockMutex(&lock->mutex); }
void __retarget_lock_release_recursive(_LOCK_T lock) { if (lock) nn::os::UnlockMutex(&lock->mutex); }
}
