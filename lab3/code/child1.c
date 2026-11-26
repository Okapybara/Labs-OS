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
        write(2, "child1 <shm_in> <sem_in> <shm_mid> <sem_mid>\n", 46);
        return 1;
    }

    int fd_in = shm_open(argv[1], O_RDWR, 0666);
    if (fd_in < 0) {
        write(2, "child1: shm_open in error\n", 26);
        return 1;
    }

    int fd_mid = shm_open(argv[3], O_RDWR, 0666);
    if (fd_mid < 0) {
        write(2, "child1: shm_open mid error\n", 27);
        return 1;
    }

    SharedBuffer *buf_in = (SharedBuffer *)mmap(NULL, sizeof(SharedBuffer), PROT_READ | PROT_WRITE, MAP_SHARED, fd_in, 0);
    if (buf_in == MAP_FAILED) {
        write(2, "child1: mmap in error\n", 22);
        return 1;
    }

    SharedBuffer *buf_mid = (SharedBuffer *)mmap(NULL, sizeof(SharedBuffer), PROT_READ | PROT_WRITE, MAP_SHARED, fd_mid, 0);
    if (buf_mid == MAP_FAILED) {
        write(2, "child1: mmap mid error\n", 23);
        return 1;
    }

    sem_t *sem_in = sem_open(argv[2], 0);
    if (sem_in == SEM_FAILED) {
        write(2, "child1: sem_open in error\n", 26);
        return 1;
    }

    sem_t *sem_mid = sem_open(argv[4], 0);
    if (sem_mid == SEM_FAILED) {
        write(2, "child1: sem_open mid error\n", 27);
        return 1;
    }


    while (1) {
        sem_wait(sem_in);

        if (buf_in->is_eof) {
            buf_mid->is_eof = 1;
            buf_mid->length = 0;
            sem_post(sem_mid);
            break;
        } 

        buf_mid->length = buf_in->length;
        buf_mid->is_eof = 0;
        
        for (int i = 0; i < buf_in->length; i++) {
            buf_mid->data[i] = tolower((unsigned char)buf_in->data[i]);
        }

        sem_post(sem_mid);
    }

    munmap(buf_in, sizeof(SharedBuffer));
    munmap(buf_mid, sizeof(SharedBuffer));
    close(fd_in);
    close(fd_mid);
    sem_close(sem_in);
    sem_close(sem_mid);

    return 0;
}
