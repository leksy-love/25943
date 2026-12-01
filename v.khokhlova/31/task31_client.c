#ifdef __sun
#define __EXTENSIONS__
#else
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>
#define SOCKET_PATH "/tmp/task31_vkhokhlova.sock"
#define MAX_LINE 1024

static struct termios terminal_settings;
static bool settings_saved = false;
static bool terminal_changed = false;

typedef struct {
    char value[MAX_LINE];
    size_t length;
} Message;

static void restore_input(void)
{
    if (settings_saved && terminal_changed) {
        tcsetattr(STDIN_FILENO, TCSANOW, &terminal_settings);
        terminal_changed = false;
    }
}

static void on_exit_signal(int sig)
{
    (void)sig;
    restore_input();
    _exit(0);
}

static void install_handlers(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));

    action.sa_handler = on_exit_signal;
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);

    signal(SIGPIPE, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);

    atexit(restore_input);
}

static void set_input_mode(void)
{
    if (!isatty(STDIN_FILENO))
        return;

    if (!settings_saved) {
        if (tcgetattr(STDIN_FILENO, &terminal_settings) == -1)
            return;
        settings_saved = true;
    }

    struct termios new_settings = terminal_settings;
    new_settings.c_lflag &= ~(ICANON | ECHO);
    new_settings.c_cc[VMIN] = 1;
    new_settings.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &new_settings) == 0)
        terminal_changed = true;
}

static void erase_character(Message *msg)
{
    if (msg->length == 0)
        return;

    msg->length--;
    msg->value[msg->length] = '\0';

    if (isatty(STDIN_FILENO))
        write(STDOUT_FILENO, "\b \b", 3);
}

static void skip_control_sequence(void)
{
    struct termios current;

    if (!terminal_changed ||
        tcgetattr(STDIN_FILENO, &current) == -1)
        return;

    struct termios temporary = current;
    temporary.c_cc[VMIN] = 0;
    temporary.c_cc[VTIME] = 1;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &temporary) == -1)
        return;

    unsigned char c;

    while (read(STDIN_FILENO, &c, 1) == 1) {
        if ((c >= 'A' && c <= 'Z') ||
            (c >= 'a' && c <= 'z') || c == '~')
            break;
    }

    tcsetattr(STDIN_FILENO, TCSANOW, &current);
}

static int read_message(Message *msg)
{
    msg->length = 0;
    msg->value[0] = '\0';

    bool interactive = isatty(STDIN_FILENO);

    while (1) {
        struct pollfd descriptor;
        descriptor.fd = STDIN_FILENO;
        descriptor.events = POLLIN;
        descriptor.revents = 0;

        int status = poll(&descriptor, 1, -1);

        if (status == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }

        unsigned char c;
        ssize_t received = read(STDIN_FILENO, &c, 1);

        if (received == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }

        if (received == 0)
            return (int)msg->length;

        if (interactive && c == 0x04)
            return (int)msg->length;

        if (c == 0x1B) {
            skip_control_sequence();
            continue;
        }

        if (interactive && (c == 0x08 || c == 0x7F)) {
            erase_character(msg);
            continue;
        }

        if (c == '\r' || c == '\n') {
            if (msg->length < MAX_LINE - 1)
                msg->value[msg->length++] = '\n';

            msg->value[msg->length] = '\0';

            if (interactive)
                write(STDOUT_FILENO, "\n", 1);

            return (int)msg->length;
        }

        if (c < 0x20 || c > 0x7E)
            continue;

        if (msg->length == MAX_LINE - 1)
            return (int)msg->length;

        msg->value[msg->length++] = (char)c;
        msg->value[msg->length] = '\0';

        if (interactive)
            write(STDOUT_FILENO, &c, 1);
    }
}

static int connect_to_server(void)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd == -1) {
        perror("socket");
        return -1;
    }

    struct sockaddr_un server;
    memset(&server, 0, sizeof(server));
    server.sun_family = AF_UNIX;

    strncpy(server.sun_path, SOCKET_PATH,
            sizeof(server.sun_path) - 1);

    for (int i = 0; i < 20; i++) {
        if (connect(fd, (struct sockaddr *)&server,
                    sizeof(server)) == 0)
            return fd;

        if (errno != ENOENT && errno != ECONNREFUSED)
            break;

        poll(NULL, 0, 50);
    }

    perror("connect");
    close(fd);
    return -1;
}

static bool transmit_message(int fd, const Message *msg)
{
    size_t offset = 0;

    while (offset < msg->length) {
        ssize_t count = write(fd, msg->value + offset,
                              msg->length - offset);

        if (count == -1) {
            if (errno == EINTR)
                continue;
            return false;
        }

        if (count == 0)
            return false;

        offset += (size_t)count;
    }

    return true;
}

int main(void)
{
    install_handlers();

    int socket_fd = connect_to_server();

    if (socket_fd == -1)
        return EXIT_FAILURE;

    set_input_mode();

    Message msg;

    while (1) {
        int count = read_message(&msg);

        if (count <= 0)
            break;

        if (!transmit_message(socket_fd, &msg))
            break;
    }

    restore_input();
    close(socket_fd);

    return EXIT_SUCCESS;
}

