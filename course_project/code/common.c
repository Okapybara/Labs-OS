#include "common.h"

#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>


ssize_t my_read(int fd, void *buf, size_t count) {
    char *p = (char *)buf;
    size_t left = count;

    while (left > 0) {
        ssize_t r = read(fd, p, left);
        if (r < 0) return -1;
        if (r == 0) return (ssize_t)(count - left);
        p += r;
        left -= (size_t)r;
    }
    return (ssize_t)count;
}

ssize_t my_write(int fd, const void *buf, size_t count) {
    const char *p = (const char *)buf;
    size_t left = count;

    while (left > 0) {
        ssize_t w = write(fd, p, left);
        if (w < 0) return -1;
        if (w == 0) return -1;
        p += w;
        left -= (size_t)w;
    }
    return (ssize_t)count;
}


void my_puts(const char *s) {
    if (!s) return;
    size_t len = strlen(s);
    my_write(STDOUT_FILENO, s, len);
    my_write(STDOUT_FILENO, "\n", 1);
}

void my_write_int(int fd, int n) {
    char buf[16];
    int i = 15;
    int neg = 0;
    unsigned int un;

    buf[i] = '\0';

    if (n < 0) {
        neg = 1;
        un = (unsigned int)(-(n + 1)) + 1u;
    } 
    else un = (unsigned int)n;

    if (un == 0) buf[--i] = '0';
    else {
        while (un > 0) {
            buf[--i] = '0' + (char)(un % 10);
            un /= 10;
        }
    }

    if (neg) buf[--i] = '-';

    my_write(fd, buf + i, strlen(buf + i));
}


void my_error(const char *msg) {
    my_write(STDERR_FILENO, "ERROR: ", 7);
    my_write(STDERR_FILENO, msg, strlen(msg));
    my_write(STDERR_FILENO, "\n", 1);
    exit(1);
}

void my_error_errno(const char *msg) {
    int saved_errno = errno;

    my_write(STDERR_FILENO, "ERROR: ", 7);
    my_write(STDERR_FILENO, msg, strlen(msg));
    my_write(STDERR_FILENO, " (errno=", 8);
    my_write_int(STDERR_FILENO, saved_errno);
    my_write(STDERR_FILENO, ")\n", 2);
    exit(1);
}


int create_fifo(const char *path) {
    if (unlink(path) < 0) {
        if (errno != ENOENT) my_error_errno("unlink");
    }
    
    if (mkfifo(path, 0666) < 0) my_error_errno("mkfifo");
    return 0;
}

void remove_fifo(const char *path) {
    if (unlink(path) < 0) {
        if (errno != ENOENT) my_error_errno("unlink");
    }
}


void *my_alloc(size_t size) {
    if (size == 0) size = 1;

    void *ptr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);

    if (ptr == MAP_FAILED) {
        my_error_errno("mmap");
        return NULL;
    }
    return ptr;
}


void my_free(void *ptr, size_t size) {
    if (ptr == NULL || size == 0) return;
    if (munmap(ptr, size) < 0) my_error_errno("munmap");
}
