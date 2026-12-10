#include "common.h"

#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>


static int g_server_fd = -1;
static int g_my_fd = -1;
static char g_my_fifo[FIFO_PATH_MAX];
static char g_game[GAME_NAME_MAX];
static char g_last_text[128];


static int read_line(char *buf, int size) {
    int n = 0;
    char c;
    while (1) {
        ssize_t r = read(STDIN_FILENO, &c, 1);
        if (r <= 0) {
            if (n == 0) return 0;
            break;
        }
        if (c == '\n') break;
        if (n < size - 1) buf[n++] = c;
    }
    buf[n] = '\0';
    return 1;
}

static void print(const char *s) {
    my_write(STDOUT_FILENO, s, strlen(s));
}

static void fill_header(msg_header_t *h, int type) {
    memset(h, 0, sizeof(*h));
    h->msg_type = type;
    h->sender_pid = getpid();
    strcpy(h->reply_fifo, g_my_fifo);
}


static void send_to_server(const void *msg, size_t size) {
    if (my_write(g_server_fd, msg, size) < 0) my_error_errno("write to server");
}


static int receive_and_print(void) {
    msg_header_t h;
    if (my_read(g_my_fd, &h, sizeof(h)) != (ssize_t)sizeof(h)) my_error("read from server");

    if (h.msg_type == MSG_GUESS_RESULT) {
        msg_result_t res;
        res.header = h;
        my_read(g_my_fd, (char *)&res + sizeof(h), sizeof(res) - sizeof(h));
        print("Bulls: ");
        my_write_int(STDOUT_FILENO, res.bulls);
        print(", cows: ");
        my_write_int(STDOUT_FILENO, res.cows);
        print("\n");
    }
    else {
        msg_text_t t;
        t.header = h;
        my_read(g_my_fd, (char *)&t + sizeof(h), sizeof(t) - sizeof(h));
        t.text[sizeof(t.text) - 1] = '\0';
        strcpy(g_last_text, t.text);
        if (h.msg_type == MSG_ERROR) print("Error: ");
        my_puts(t.text);
    }
    return h.msg_type;
}

static void leave_silently(void) {
    msg_header_t h;
    fill_header(&h, MSG_LEAVE_GAME);
    send_to_server(&h, sizeof(h));

    msg_text_t t;
    my_read(g_my_fd, &t, sizeof(t));
    g_game[0] = '\0';
}

static void skip_message(void) {
    msg_header_t h;
    if (my_read(g_my_fd, &h, sizeof(h)) != (ssize_t)sizeof(h)) my_error("read from server");
    if (h.msg_type == MSG_GUESS_RESULT) {
        msg_result_t r;
        my_read(g_my_fd, (char *)&r + sizeof(h), sizeof(r) - sizeof(h));
    }
    else {
        msg_text_t t;
        my_read(g_my_fd, (char *)&t + sizeof(h), sizeof(t) - sizeof(h));
    }
}

static int wait_reply(void) {
    while (1) {
        int type = receive_and_print();
        if (type == MSG_GAME_OVER) {
            skip_message(); 
            leave_silently();
        }
        return type;
    }
}

static int is_good_guess(const char *s) {
    if (strlen(s) != SECRET_LEN) return 0;
    for (int i = 0; i < SECRET_LEN; i++) {
        if (s[i] < '0' || s[i] > '9') return 0;
        for (int j = 0; j < i; j++) {
            if (s[i] == s[j]) return 0;
        }
    }
    return 1;
}


static void cmd_create(void) {
    msg_create_game_t msg;
    char line[BUF_SIZE];

    fill_header(&msg.header, MSG_CREATE_GAME);
    memset(msg.game_name, 0, sizeof(msg.game_name));

    print("Game name: ");
    if (!read_line(line, sizeof(line))) return;
    if (strlen(line) >= GAME_NAME_MAX) {
        my_puts("Game name is too long");
        return;
    }
    strcpy(msg.game_name, line);

    print("Number of players (1-4): ");
    if (!read_line(line, sizeof(line))) return;
    msg.max_players = atoi(line);

    send_to_server(&msg, sizeof(msg));
    if (wait_reply() == MSG_OK) strcpy(g_game, msg.game_name);
}

static void cmd_find(void) {
    msg_header_t h;
    fill_header(&h, MSG_FIND_GAME);
    send_to_server(&h, sizeof(h));

    if (wait_reply() == MSG_OK) {
        const char *prefix = "Joined game: ";
        strncpy(g_game, g_last_text + strlen(prefix), GAME_NAME_MAX - 1);
        g_game[GAME_NAME_MAX - 1] = '\0';
    }
}

static void cmd_join(void) {
    msg_join_game_t msg;
    char line[BUF_SIZE];

    fill_header(&msg.header, MSG_JOIN_GAME);
    memset(msg.game_name, 0, sizeof(msg.game_name));

    print("Game name: ");
    if (!read_line(line, sizeof(line))) return;
    if (strlen(line) >= GAME_NAME_MAX) {
        my_puts("Game name is too long");
        return;
    }
    strcpy(msg.game_name, line);

    send_to_server(&msg, sizeof(msg));
    if (wait_reply() == MSG_OK) strcpy(g_game, msg.game_name);
}

static void cmd_guess(void) {
    char line[BUF_SIZE];

    if (g_game[0] == '\0') {
        my_puts("You're not in the game. Create a new game or find it.");
        return;
    }

    print("Your number (4 different digits): ");
    if (!read_line(line, sizeof(line))) return;
    if (!is_good_guess(line)) {
        my_puts("You need 4 different digits, for example 0123");
        return;
    }

    msg_guess_t msg;
    fill_header(&msg.header, MSG_MAKE_GUESS);
    memset(msg.game_name, 0, sizeof(msg.game_name));
    strcpy(msg.game_name, g_game);
    msg.guess = atoi(line);

    send_to_server(&msg, sizeof(msg));
    if (wait_reply() == MSG_GAME_WON) {
        leave_silently();
    }
}

static void cmd_leave(void) {
    msg_header_t h;
    fill_header(&h, MSG_LEAVE_GAME);
    send_to_server(&h, sizeof(h));
    wait_reply();
    g_game[0] = '\0';
}


int main(void) {
    snprintf(g_my_fifo, sizeof(g_my_fifo), CLIENT_FIFO_FMT, getpid());
    create_fifo(g_my_fifo);

    g_my_fd = open(g_my_fifo, O_RDWR);
    if (g_my_fd < 0) my_error_errno("open my fifo");

    g_server_fd = open(SERVER_FIFO, O_WRONLY);
    if (g_server_fd < 0) {
        remove_fifo(g_my_fifo);
        my_error("Server is not running");
    }

    g_game[0] = '\0';
    my_puts("Bulls and cows. Guess a number with 4 different digits.");

    char line[BUF_SIZE];
    while (1) {
        my_puts("");
        my_puts("1 - Create a new game.");
        my_puts("2 - Find the game (server will select it)");
        my_puts("3 - Join the game by its name");
        my_puts("4 - Made a move");
        my_puts("5 - Leave the game");
        my_puts("0 - Exit the program");
        if (g_game[0] != '\0') {
            print("Current game: ");
            my_puts(g_game);
        }
        print("> ");

        if (!read_line(line, sizeof(line))) break;

        if (strcmp(line, "1") == 0) cmd_create();
        else if (strcmp(line, "2") == 0) cmd_find();
        else if (strcmp(line, "3") == 0) cmd_join();
        else if (strcmp(line, "4") == 0) cmd_guess();
        else if (strcmp(line, "5") == 0) cmd_leave();
        else if (strcmp(line, "0") == 0) break;
        else my_puts("Unknown command");
    }

    if (g_game[0] != '\0') leave_silently();

    close(g_server_fd);
    close(g_my_fd);
    remove_fifo(g_my_fifo);
    my_puts("Bye!");
    return 0;
}
