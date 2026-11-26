#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <semaphore.h>
#include <string.h>
#include <ctype.h>

#define MAX_DATA 1024

typedef struct SharedBuffer {
    int length;
    int is_eof;
    char data[MAX_DATA];
} SharedBuffer;

int main(int argc, char *argv[]) {
    if (argc != 5) {
        write(2, "child2 <shm_mid> <sem_mid> <shm_out> <sem_out>\n", 47);
        return 1;
    }

    int fd_mid = shm_open(argv[1], O_RDWR, 0666);
    if (fd_mid < 0) {
        write(2, "child2: shm_open mid error\n", 27);
        return 1;
    }

    int fd_out = shm_open(argv[3], O_RDWR, 0666);
    if (fd_out < 0) {
        write(2, "child2: shm_open out error\n", 27);
        return 1;
    }

    SharedBuffer *buf_mid = (SharedBuffer *)mmap(NULL, sizeof(SharedBuffer), PROT_READ | PROT_WRITE, MAP_SHARED, fd_mid, 0);
    if (buf_mid == MAP_FAILED) {
        write(2, "child2: mmap mid error\n", 23);
        return 1;
    }

    SharedBuffer *buf_out = (SharedBuffer *)mmap(NULL, sizeof(SharedBuffer), PROT_READ | PROT_WRITE, MAP_SHARED, fd_out, 0);
    if (buf_out == MAP_FAILED) {
        write(2, "child2: mmap out error\n", 23);
        return 1;
    }

    sem_t *sem_mid = sem_open(argv[2], 0);
    if (sem_mid == SEM_FAILED) {
        write(2, "child2: sem_open mid error\n", 27);
        return 1;
    }

    sem_t *sem_out = sem_open(argv[4], 0);
    if (sem_out == SEM_FAILED) {
        write(2, "child2: sem_open out error\n", 27);
        return 1;
    }

    
    while (1) {
        sem_wait(sem_mid);

        if (buf_mid->is_eof) {
            buf_out->is_eof = 1;
            buf_out->length = 0;
            sem_post(sem_out);
            break; 
        }

        buf_out->length = buf_mid->length;
        buf_out->is_eof = 0;
        
        for (int i = 0; i < buf_mid->length; i++) {
            if (isspace((unsigned char)buf_mid->data[i])) buf_out->data[i] = '_';
            else buf_out->data[i] = buf_mid->data[i];
        }

        sem_post(sem_out);
    }

    munmap(buf_mid, sizeof(SharedBuffer));
    munmap(buf_out, sizeof(SharedBuffer));
    close(fd_mid);
    close(fd_out);
    sem_close(sem_mid);
    sem_close(sem_out);

    return 0;
}
