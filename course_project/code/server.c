#include "common.h"

#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>


static game_t *g_games = NULL;
static int g_games_size = 0;
static int g_server_fd = -1;

static void on_ctrl_c(int sig) {
    (void)sig;
    if (unlink(SERVER_FIFO) < 0) {
        if (errno != ENOENT) my_error_errno("unlink");
    }
    my_puts("\nServer stopped.");
    _exit(0);
}

static void cleanup(void) {
    if (g_server_fd >= 0) {
        close(g_server_fd);
        g_server_fd = -1;
    }

    remove_fifo(SERVER_FIFO);
    if (g_games != NULL) {
        my_free(g_games, g_games_size);
        g_games = NULL;
    }
}

static void send_to_client(const char *reply_fifo, const void *msg, size_t size) {
    int fd = open(reply_fifo, O_WRONLY | O_NONBLOCK);
    if (fd < 0) return;
    my_write(fd, msg, size);
    close(fd);
}

static void generate_secret(char secret[SECRET_LEN + 1]) {
    int digits[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};

    for (int i = 9; i > 0; i--) {
        int j = rand() % (i + 1);
        int tmp = digits[i];
        digits[i] = digits[j];
        digits[j] = tmp;
    }

    for (int i = 0; i < SECRET_LEN; i++) {
        secret[i] = '0' + digits[i];
    }

    secret[SECRET_LEN] = '\0';
}

static void count_bulls_cows(int guess, const char *secret, int *bulls, int *cows) {
    char g[SECRET_LEN + 1];

    g[SECRET_LEN] = '\0';

    for (int i = SECRET_LEN - 1; i >= 0; i--) {
        g[i] = '0' + guess % 10;
        guess /= 10;
    }

    *bulls = 0;
    *cows = 0;

    for (int i = 0; i < SECRET_LEN; i++) {
        if (g[i] == secret[i]) (*bulls)++;
        else {
            for (int j = 0; j < SECRET_LEN; j++) {
                if (i != j && g[i] == secret[j]) {
                    (*cows)++;
                    break;
                }
            }
        }
    }
}

static int find_game_by_name(const char *name) {
    for (int i = 0; i < MAX_GAMES; i++) {
        if (g_games[i].used && strcmp(g_games[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static int find_free_game(void) {
    for (int i = 0; i < MAX_GAMES; i++) {
        if (g_games[i].used && !g_games[i].finished && g_games[i].current_players < g_games[i].max_players) {
            return i;
        }
    }
    return -1;
}

static int find_empty_slot(void) {
    for (int i = 0; i < MAX_GAMES; i++) {
        if (!g_games[i].used) return i;
    }
    return -1;
}

static int player_in_any_game(int pid) {
    for (int i = 0; i < MAX_GAMES; i++) {
        if (!g_games[i].used) continue;
        for (int j = 0; j < g_games[i].max_players; j++) {
            if (g_games[i].players[j].active && g_games[i].players[j].pid == pid) {
                return 1;
            }
        }
    }
    return 0;
}

static int reopen_fifo(void) {
    if (g_server_fd >= 0) {
        close(g_server_fd);
        g_server_fd = -1; 
    }

    g_server_fd = open(SERVER_FIFO, O_RDWR);
    if (g_server_fd < 0) {
        if (errno == EINTR) return -1;
        my_puts("reopen server fifo failed");
        return -1;
    }
    return g_server_fd;
}



static void handle_create_game(const msg_create_game_t *msg) {
    msg_text_t reply;
    reply.header.msg_type = MSG_OK;
    reply.header.sender_pid = 0;
    reply.header.reply_fifo[0] = '\0';

    if (strlen(msg->game_name) >= GAME_NAME_MAX) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "Game name too long");
        send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
        return;
    }

    if (strlen(msg->game_name) == 0) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "Game name cannot be empty");
        send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
        return;
    }

    if (player_in_any_game(msg->header.sender_pid)) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "You are already in a game. Leave it first.");
        send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
        return;
    }

    if (find_game_by_name(msg->game_name) >= 0) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "Game with this name already exists");
        send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
        return;
    }

    int slot = find_empty_slot();
    if (slot < 0) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "No free game slots");
        send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
        return;
    }

    int max_p = msg->max_players;
    if (max_p < 1) max_p = 1;
    if (max_p > MAX_PLAYERS) max_p = MAX_PLAYERS;

    game_t *g = &g_games[slot];
    g->used = 1;
    strcpy(g->name, msg->game_name);
    generate_secret(g->secret);
    my_puts(g->secret); // для теста
    g->max_players = max_p;
    g->current_players = 1;
    g->finished = 0;

    for (int i = 0; i < MAX_PLAYERS; i++) {
        g->players[i].active = 0;
        g->players[i].pid = 0;
        g->players[i].reply_fifo[0] = '\0';
        g->players[i].has_won = 0;
    }
    g->players[0].active = 1;
    g->players[0].pid = msg->header.sender_pid;
    strcpy(g->players[0].reply_fifo, msg->header.reply_fifo);
    g->players[0].has_won = 0;

    strcpy(reply.text, "Game created. Secret has ");
    strcat(reply.text, "4 digits. Good luck!");
    send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
}


static void handle_find_game(const msg_header_t *header) {
    msg_text_t reply;
    reply.header.msg_type = MSG_OK;
    reply.header.sender_pid = 0;
    reply.header.reply_fifo[0] = '\0';

    if (player_in_any_game(header->sender_pid)) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "You are already in a game. Leave it first.");
        send_to_client(header->reply_fifo, &reply, sizeof(reply));
        return;
    }

    int slot = find_free_game();
    if (slot < 0) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "No available games");
        send_to_client(header->reply_fifo, &reply, sizeof(reply));
        return;
    }

    game_t *g = &g_games[slot];
    int player_idx = -1;
    for (int i = 0; i < g->max_players; i++) {
        if (!g->players[i].active) {
            player_idx = i;
            break;
        }
    }
    if (player_idx < 0) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "Game is full");
        send_to_client(header->reply_fifo, &reply, sizeof(reply));
        return;
    }

    g->players[player_idx].active = 1;
    g->players[player_idx].pid = header->sender_pid;
    strcpy(g->players[player_idx].reply_fifo, header->reply_fifo);
    g->players[player_idx].has_won = 0;
    g->current_players++;

    strcpy(reply.text, "Joined game: ");
    strcat(reply.text, g->name);
    send_to_client(header->reply_fifo, &reply, sizeof(reply));
}


static void handle_join_game(const msg_join_game_t *msg) {
    msg_text_t reply;
    reply.header.msg_type = MSG_OK;
    reply.header.sender_pid = 0;
    reply.header.reply_fifo[0] = '\0';

    if (player_in_any_game(msg->header.sender_pid)) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "You are already in a game. Leave it first.");
        send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
        return;
    }

    int slot = find_game_by_name(msg->game_name);
    if (slot < 0) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "Game not found");
        send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
        return;
    }

    game_t *g = &g_games[slot];
    if (g->finished) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "Game is finished");
        send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
        return;
    }
    if (g->current_players >= g->max_players) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "Game is full");
        send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
        return;
    }

    int player_idx = -1;
    for (int i = 0; i < g->max_players; i++) {
        if (!g->players[i].active) {
            player_idx = i;
            break;
        }
    }
    if (player_idx < 0) {
        reply.header.msg_type = MSG_ERROR;
        strcpy(reply.text, "No free slots in game");
        send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
        return;
    }

    g->players[player_idx].active = 1;
    g->players[player_idx].pid = msg->header.sender_pid;
    strcpy(g->players[player_idx].reply_fifo, msg->header.reply_fifo);
    g->players[player_idx].has_won = 0;
    g->current_players++;

    strcpy(reply.text, "Joined game: ");
    strcat(reply.text, g->name);
    send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
}


static void handle_guess(const msg_guess_t *msg) {
    msg_result_t reply;
    reply.header.msg_type = MSG_GUESS_RESULT;
    reply.header.sender_pid = 0;
    reply.header.reply_fifo[0] = '\0';
    reply.bulls = 0;
    reply.cows = 0;
    reply.game_won = 0;

    int slot = find_game_by_name(msg->game_name);
    if (slot < 0) {
        msg_text_t err;
        err.header.msg_type = MSG_ERROR;
        err.header.sender_pid = 0;
        err.header.reply_fifo[0] = '\0';
        strcpy(err.text, "Game not found");
        send_to_client(msg->header.reply_fifo, &err, sizeof(err));
        return;
    }

    game_t *g = &g_games[slot];

    if (g->finished) {
        msg_text_t err;
        err.header.msg_type = MSG_ERROR;
        err.header.sender_pid = 0;
        err.header.reply_fifo[0] = '\0';
        strcpy(err.text, "Game is already finished");
        send_to_client(msg->header.reply_fifo, &err, sizeof(err));
        return;
    }

    int player_idx = -1;
    for (int i = 0; i < g->max_players; i++) {
        if (g->players[i].active && g->players[i].pid == msg->header.sender_pid) {
            player_idx = i;
            break;
        }
    }
    if (player_idx < 0) {
        msg_text_t err;
        err.header.msg_type = MSG_ERROR;
        err.header.sender_pid = 0;
        err.header.reply_fifo[0] = '\0';
        strcpy(err.text, "You are not in this game");
        send_to_client(msg->header.reply_fifo, &err, sizeof(err));
        return;
    }

    if (g->players[player_idx].has_won) {
        msg_text_t err;
        err.header.msg_type = MSG_ERROR;
        err.header.sender_pid = 0;
        err.header.reply_fifo[0] = '\0';
        strcpy(err.text, "You have already won");
        send_to_client(msg->header.reply_fifo, &err, sizeof(err));
        return;
    }

    count_bulls_cows(msg->guess, g->secret, &reply.bulls, &reply.cows);

    if (reply.bulls == SECRET_LEN) {
        reply.game_won = 1;
        g->players[player_idx].has_won = 1;
        g->finished = 1;
        
        msg_text_t win_msg;
        win_msg.header.msg_type = MSG_GAME_WON;
        win_msg.header.sender_pid = 0;
        win_msg.header.reply_fifo[0] = '\0';
        strcpy(win_msg.text, "Congratulations! You guessed the number!");
        send_to_client(msg->header.reply_fifo, &win_msg, sizeof(win_msg));
        
        for (int i = 0; i < g->max_players; i++) {
            if (g->players[i].active && i != player_idx) {
                msg_text_t over_msg;
                over_msg.header.msg_type = MSG_GAME_OVER;
                over_msg.header.sender_pid = 0;
                over_msg.header.reply_fifo[0] = '\0';
                strcpy(over_msg.text, "Game over! Another player guessed the number.");
                send_to_client(g->players[i].reply_fifo, &over_msg, sizeof(over_msg));
            }
        }
        
        return;
    }

    send_to_client(msg->header.reply_fifo, &reply, sizeof(reply));
}


static void handle_leave_game(const msg_header_t *header) {
    for (int g = 0; g < MAX_GAMES; g++) {
        if (!g_games[g].used) continue;
        for (int p = 0; p < g_games[g].max_players; p++) {
            if (g_games[g].players[p].active && g_games[g].players[p].pid == header->sender_pid) {
                g_games[g].players[p].active = 0;
                g_games[g].players[p].pid = 0;
                g_games[g].players[p].reply_fifo[0] = '\0';
                g_games[g].players[p].has_won = 0;

                g_games[g].current_players--;

                if (g_games[g].current_players <= 0 || g_games[g].finished) {
                    g_games[g].used = 0;
                    g_games[g].finished = 0;
                    g_games[g].current_players = 0;
                    g_games[g].max_players = 0;
                    g_games[g].secret[0] = '\0';
                    g_games[g].name[0] = '\0';
                    for (int k = 0; k < MAX_PLAYERS; k++) {
                        g_games[g].players[k].active = 0;
                        g_games[g].players[k].pid = 0;
                        g_games[g].players[k].reply_fifo[0] = '\0';
                        g_games[g].players[k].has_won = 0;
                    }
                }

                msg_text_t reply;
                reply.header.msg_type = MSG_OK;
                reply.header.sender_pid = 0;
                reply.header.reply_fifo[0] = '\0';
                strcpy(reply.text, "Left the game");
                send_to_client(header->reply_fifo, &reply, sizeof(reply));
                return;
            }
        }
    }

    msg_text_t reply;
    reply.header.msg_type = MSG_ERROR;
    reply.header.sender_pid = 0;
    reply.header.reply_fifo[0] = '\0';
    strcpy(reply.text, "You are not in any game");
    send_to_client(header->reply_fifo, &reply, sizeof(reply));
}



static void server_loop(void) {
    while (1) {
        msg_header_t header;
        ssize_t r = my_read(g_server_fd, &header, sizeof(header));
        if (r == 0) {
            if (reopen_fifo() < 0) return;
            continue;
        }
        if (r < 0) {
            if (errno == EINTR) {
                break;
            }

            my_puts("read header failed\n");
            return;
        }
        if (r != (ssize_t)sizeof(header)) {
            my_puts("partial header read, resetting FIFO");
            if (reopen_fifo() < 0) return;
            continue;
        }

        switch (header.msg_type) {
            case MSG_CREATE_GAME: {
                msg_create_game_t msg;
                msg.header = header;
                size_t rest = sizeof(msg) - sizeof(header);
                ssize_t r = my_read(g_server_fd, (char*)&msg + sizeof(header), rest);
                if (r < 0 && errno == EINTR) {
                    continue;
                }
                if (r != (ssize_t)rest) {
                    my_puts("partial create_game read, resetting FIFO");
                    if (reopen_fifo() < 0) return;
                    continue;
                }
                handle_create_game(&msg);
                break;
            }
            case MSG_FIND_GAME: {
                handle_find_game(&header);
                break;
            }
            case MSG_JOIN_GAME: {
                msg_join_game_t msg;
                msg.header = header;
                size_t rest = sizeof(msg) - sizeof(header);
                ssize_t r = my_read(g_server_fd, (char*)&msg + sizeof(header), rest);
                if (r < 0 && errno == EINTR) {
                    continue;
                }
                if (r != (ssize_t)rest) {
                    my_puts("partial join_game read, resetting FIFO");
                    if (reopen_fifo() < 0) return;
                    continue;
                }
                handle_join_game(&msg);
                break;
            }
            case MSG_MAKE_GUESS: {
                msg_guess_t msg;
                msg.header = header;
                size_t rest = sizeof(msg) - sizeof(header);
                ssize_t r = my_read(g_server_fd, (char*)&msg + sizeof(header), rest);
                if (r < 0 && errno == EINTR) {
                    continue;
                }
                if (r != (ssize_t)rest) {
                    my_puts("partial guess read, resetting FIFO");
                    if (reopen_fifo() < 0) return;
                    continue;
                }
                handle_guess(&msg);
                break;
            }
            case MSG_LEAVE_GAME: {
                handle_leave_game(&header);
                break;
            }
            default:
                my_puts("Unknown message type, resetting FIFO");
                if (reopen_fifo() < 0) return;
                break;
        }
    }
}


int main(void) {
    srand(time(NULL));

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_ctrl_c); 

    create_fifo(SERVER_FIFO);

    if (reopen_fifo() < 0) {
        cleanup();
        return 1;
    }

    g_games_size = MAX_GAMES * sizeof(game_t);
    g_games = (game_t *)my_alloc(g_games_size);

    my_puts("Server started. Waiting for clients...");

    server_loop();

    cleanup();
    my_puts("Server stopped because of an error.");
    return 0;
}
