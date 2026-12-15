// newlib system calls for toolchains without libsysbase: the heap is exlaunch's fake heap, and there are no files or processes
#include <errno.h>
#include <stddef.h>
#include <sys/stat.h>

char* fake_heap_start;
char* fake_heap_end;

void* _sbrk(ptrdiff_t incr) {
    static char* brk;
    if (!brk) brk = fake_heap_start;
    if (!brk || brk + incr > fake_heap_end) {
        errno = ENOMEM;
        return (void*)-1;
    }
    char* old = brk;
    brk += incr;
    return old;
}

int _close(int fd) { (void)fd; errno = ENOSYS; return -1; }
int _fstat(int fd, struct stat* st) { (void)fd; (void)st; errno = ENOSYS; return -1; }
int _isatty(int fd) { (void)fd; return 0; }
int _lseek(int fd, int off, int whence) { (void)fd; (void)off; (void)whence; errno = ENOSYS; return -1; }
int _read(int fd, void* buf, size_t n) { (void)fd; (void)buf; (void)n; errno = ENOSYS; return -1; }
int _write(int fd, const void* buf, size_t n) { (void)fd; (void)buf; (void)n; errno = ENOSYS; return -1; }
int _getpid(void) { return 1; }
int _kill(int pid, int sig) { (void)pid; (void)sig; errno = ENOSYS; return -1; }
void _exit(int code) { (void)code; for (;;) __builtin_trap(); }
