/*
 * Minimal newlib system call layer: route stdout/stderr to the console UART
 * and give malloc() a bounded heap between the end of .bss and the main stack.
 */
#include <errno.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>

#include "board.h"

/* Translates "\n" to "\r\n" (like Zephyr's console) so serial terminals
 * return to column 0 at the end of each line. */
int _write(int fd, const char *buf, int len)
{
    const char *start = buf;
    const char *end = buf + len;

    if (fd != STDOUT_FILENO && fd != STDERR_FILENO) {
        errno = EBADF;
        return -1;
    }

    for (const char *p = buf; p < end; p++) {
        if (*p == '\n') {
            if (p > start) {
                board_console_write(start, (size_t)(p - start));
            }
            board_console_write("\r\n", 2);
            start = p + 1;
        }
    }
    if (end > start) {
        board_console_write(start, (size_t)(end - start));
    }
    return len;
}

int _read(int fd, char *buf, int len)
{
    (void)fd;
    (void)buf;
    (void)len;
    errno = ENOSYS;
    return -1;
}

int _close(int fd)
{
    (void)fd;
    return -1;
}

int _lseek(int fd, int offset, int whence)
{
    (void)fd;
    (void)offset;
    (void)whence;
    return 0;
}

int _fstat(int fd, struct stat *st)
{
    (void)fd;
    st->st_mode = S_IFCHR;
    return 0;
}

/* Report a terminal so newlib line-buffers stdout (printf("...\n") flushes). */
int _isatty(int fd)
{
    (void)fd;
    return 1;
}

int _getpid(void)
{
    return 1;
}

int _kill(int pid, int sig)
{
    (void)pid;
    (void)sig;
    errno = EINVAL;
    return -1;
}

void _exit(int status)
{
    (void)status;
    for (;;) {
    }
}

void *_sbrk(ptrdiff_t incr)
{
    extern uint8_t end;              /* linker: end of .bss */
    extern uint8_t _estack;          /* linker: top of RAM */
    extern uint32_t _Min_Stack_Size; /* linker: reserved main stack */
    static uint8_t *heap_end;

    const uint8_t *limit = &_estack - (uintptr_t)&_Min_Stack_Size;
    uint8_t *prev;

    if (heap_end == NULL) {
        heap_end = &end;
    }
    if (heap_end + incr > limit) {
        errno = ENOMEM;
        return (void *)-1;
    }
    prev = heap_end;
    heap_end += incr;
    return prev;
}
