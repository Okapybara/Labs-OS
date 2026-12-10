#ifndef COMMON_H
#define COMMON_H

#include <sys/types.h>


#define SERVER_FIFO "/tmp/bc_server_fifo"
#define CLIENT_FIFO_FMT "/tmp/bc_client_%d"
#define FIFO_PATH_MAX 64

#define SECRET_LEN 4
#define MAX_PLAYERS 4
#define MAX_GAMES 16
#define GAME_NAME_MAX 32

#define BUF_SIZE 256

#define MSG_CREATE_GAME 1  
#define MSG_FIND_GAME 2
#define MSG_JOIN_GAME 3
#define MSG_MAKE_GUESS 4
#define MSG_LEAVE_GAME 5

#define MSG_OK 10
#define MSG_ERROR 11
#define MSG_GAME_LIST 12
#define MSG_GUESS_RESULT 13
#define MSG_GAME_WON 14
#define MSG_GAME_OVER 15


typedef struct {
    int msg_type;
    int sender_pid;
    char reply_fifo[FIFO_PATH_MAX];
} msg_header_t;

typedef struct {
    msg_header_t header;
    char game_name[GAME_NAME_MAX];
    int max_players;
} msg_create_game_t;

typedef struct {
    msg_header_t header;
    char game_name[GAME_NAME_MAX];
} msg_join_game_t;

typedef struct {
    msg_header_t header;
    char game_name[GAME_NAME_MAX];
    int guess;
} msg_guess_t;

typedef struct {
    msg_header_t header;
    int bulls;
    int cows;
    int game_won;
} msg_result_t;

typedef struct {
    msg_header_t header;
    char text[128];
} msg_text_t;


typedef struct {
    int active;
    int pid;
    char reply_fifo[FIFO_PATH_MAX];
    int has_won;
} player_slot_t;

typedef struct {
    int used;
    char name[GAME_NAME_MAX];
    char secret[SECRET_LEN + 1];
    int max_players;
    int current_players;
    player_slot_t players[MAX_PLAYERS];
    int finished;
} game_t;


ssize_t my_read(int fd, void *buf, size_t count);
ssize_t my_write(int fd, const void *buf, size_t count);

void my_puts(const char *s);
void my_write_int(int fd, int n);

void my_error(const char *msg);
void my_error_errno(const char *msg);

int  create_fifo(const char *path);
void remove_fifo(const char *path);

void *my_alloc(size_t size);
void  my_free(void *ptr, size_t size);

#endif /* COMMON_H */
