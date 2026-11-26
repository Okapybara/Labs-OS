#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <semaphore.h>
#include <sys/wait.h>
#include <string.h>
#include <stdio.h>

#define MAX_DATA 1024

typedef struct SharedBuffer {
    int length;
    int is_eof;
    char data[MAX_DATA];
} SharedBuffer;

int main() {
    pid_t pid = getpid();
    char shm_in_name[64], sem_in_name[64];
    char shm_mid_name[64], sem_mid_name[64];
    char shm_out_name[64], sem_out_name[64];

    snprintf(shm_in_name, sizeof(shm_in_name), "/lab3_shm_in_%d", pid);
    snprintf(sem_in_name, sizeof(sem_in_name), "/lab3_sem_in_%d", pid);
    snprintf(shm_mid_name, sizeof(shm_mid_name), "/lab3_shm_mid_%d", pid);
    snprintf(sem_mid_name, sizeof(sem_mid_name), "/lab3_sem_mid_%d", pid);
    snprintf(shm_out_name, sizeof(shm_out_name), "/lab3_shm_out_%d", pid);
    snprintf(sem_out_name, sizeof(sem_out_name), "/lab3_sem_out_%d", pid);

    int fd_in = shm_open(shm_in_name, O_CREAT | O_RDWR, 0666);
    int fd_mid = shm_open(shm_mid_name, O_CREAT | O_RDWR, 0666);
    int fd_out = shm_open(shm_out_name, O_CREAT | O_RDWR, 0666);

    if (fd_in < 0 || fd_mid < 0 || fd_out < 0) {
        write(2, "shm_open error\n", 16);
        return 1;
    }

    if (ftruncate(fd_in, sizeof(SharedBuffer)) < 0 || ftruncate(fd_mid, sizeof(SharedBuffer)) < 0 || ftruncate(fd_out, sizeof(SharedBuffer)) < 0) {
        write(2, "ftruncate error\n", 16);
        return 1;
    }

    SharedBuffer *buf_in = mmap(NULL, sizeof(SharedBuffer), PROT_READ | PROT_WRITE, MAP_SHARED, fd_in, 0);
    SharedBuffer *buf_mid = mmap(NULL, sizeof(SharedBuffer), PROT_READ | PROT_WRITE, MAP_SHARED, fd_mid, 0);
    SharedBuffer *buf_out = mmap(NULL, sizeof(SharedBuffer), PROT_READ | PROT_WRITE, MAP_SHARED, fd_out, 0);

    if (buf_in == MAP_FAILED || buf_mid == MAP_FAILED || buf_out == MAP_FAILED) {
        write(2, "mmap error\n", 11);
        return 1;
    }

    sem_t *sem_in = sem_open(sem_in_name, O_CREAT, 0666, 0);
    sem_t *sem_mid = sem_open(sem_mid_name, O_CREAT, 0666, 0);
    sem_t *sem_out = sem_open(sem_out_name, O_CREAT, 0666, 0);

    if (sem_in == SEM_FAILED || sem_mid == SEM_FAILED || sem_out == SEM_FAILED) {
        write(2, "sem_open error\n", 15);
        return 1;
    }

    pid_t child1_pid = fork();
    if (child1_pid < 0) {
        write(2, "fork child1 error\n", 19);
        return 1;
    }
    if (child1_pid == 0) {
        execl("./child1", "child1", shm_in_name, sem_in_name, shm_mid_name, sem_mid_name, NULL);
        write(2, "execl child1 error\n", 20);
        _exit(1);
    }

    pid_t child2_pid = fork();
    if (child2_pid < 0) {
        write(2, "fork child2 error\n", 19);
        return 1;
    }
    if (child2_pid == 0) {
        execl("./child2", "child2", shm_mid_name, sem_mid_name, shm_out_name, sem_out_name, NULL);
        write(2, "execl child2 error\n", 20);
        _exit(1);
    }

    char inbuf[MAX_DATA];
    ssize_t bytes_read;

    while ((bytes_read = read(0, inbuf, sizeof(inbuf))) > 0) {
        buf_in->length = bytes_read;
        buf_in->is_eof = 0;
        memcpy(buf_in->data, inbuf, bytes_read);

        sem_post(sem_in);

        sem_wait(sem_out);

        if (write(1, buf_out->data, buf_out->length) < 0) {
            write(2, "write stdout error\n", 19);
            return 1;
        }

        if (buf_out->length == 0 || buf_out->data[buf_out->length - 1] != '\n') {
            write(1, "\n", 1);
        }
    }

    if (bytes_read < 0) {
        write(2, "read stdin error\n", 17);
        return 1;
    }

    buf_in->is_eof = 1;
    buf_in->length = 0;
    sem_post(sem_in);

    int status;
    waitpid(child1_pid, &status, 0);
    waitpid(child2_pid, &status, 0);

    munmap(buf_in, sizeof(SharedBuffer));
    munmap(buf_mid, sizeof(SharedBuffer));
    munmap(buf_out, sizeof(SharedBuffer));
    
    close(fd_in);
    close(fd_mid);
    close(fd_out);

    sem_close(sem_in);
    sem_close(sem_mid);
    sem_close(sem_out);

    shm_unlink(shm_in_name);
    shm_unlink(shm_mid_name);
    shm_unlink(shm_out_name);

    sem_unlink(sem_in_name);
    sem_unlink(sem_mid_name);
    sem_unlink(sem_out_name);

    return 0;
}
