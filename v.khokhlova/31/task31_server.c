#ifdef __sun
#define __EXTENSIONS__
#else
#define _GNU_SOURCE
#endif

#include <ctype.h>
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
#include <sys/time.h>
#include <unistd.h>

#define SOCKET_PATH "/tmp/task31_vkhokhlova.sock"
#define CLIENT_LIMIT 64
#define BUFFER_SIZE 1

static volatile sig_atomic_t server_active = 1;

static hrtime_t start_times[CLIENT_LIMIT + 1];
static size_t byte_counts[CLIENT_LIMIT + 1];

static void stop_server(int signal_number)
{
    (void)signal_number;
    server_active = 0;
}

static void setup_signals(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));

    action.sa_handler = stop_server;
    sigemptyset(&action.sa_mask);

    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);

    signal(SIGTTOU, SIG_IGN);
}

static int create_listener(void)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd == -1) {
        perror("socket");
        return -1;
    }

    struct sockaddr_un address;
    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;

    strncpy(address.sun_path, SOCKET_PATH,
            sizeof(address.sun_path) - 1);

    unlink(SOCKET_PATH);

    if (bind(fd, (struct sockaddr *)&address,
             sizeof(address)) == -1) {
        perror("bind");
        close(fd);
        return -1;
    }

    if (listen(fd, 16) == -1) {
        perror("listen");
        close(fd);
        unlink(SOCKET_PATH);
        return -1;
    }

    return fd;
}

static void initialize_poll(struct pollfd *items)
{
    for (int i = 0; i <= CLIENT_LIMIT; i++) {
        items[i].fd = -1;
        items[i].events = POLLIN;
        items[i].revents = 0;
    }
}

static void register_client(struct pollfd *items, int client_fd)
{
    for (int i = 1; i <= CLIENT_LIMIT; i++) {
        if (items[i].fd == -1) {
            items[i].fd = client_fd;
            items[i].events = POLLIN;
            items[i].revents = 0;

            start_times[i] = gethrtime();
            byte_counts[i] = 0;

            return;
        }
    }

    fprintf(stderr, "Maximum number of clients reached\n");
    close(client_fd);
}

static void accept_client(int listener, struct pollfd *items)
{
    int client_fd = accept(listener, NULL, NULL);

    if (client_fd == -1) {
        if (errno != EINTR)
            perror("accept");
        return;
    }

    register_client(items, client_fd);
}

static void remove_client(struct pollfd *item)
{
    close(item->fd);
    item->fd = -1;
    item->revents = 0;
}

static void process_clients(struct pollfd *items)
{
    for (int i = 1; i <= CLIENT_LIMIT; i++) {
        if (items[i].fd == -1)
            continue;

        if (items[i].revents & (POLLIN | POLLHUP | POLLERR)) {
            char symbol;
            ssize_t result = read(items[i].fd, &symbol, BUFFER_SIZE);

            if (result > 0) {
                byte_counts[i] += (size_t)result;

                symbol = (char)toupper((unsigned char)symbol);

                if (write(STDOUT_FILENO, &symbol, 1) == -1 &&
                    errno != EINTR)
                    perror("write");

            } else if (result == 0) {
                hrtime_t end_time = gethrtime();

                double elapsed =
                    (double)(end_time - start_times[i]) / 1000000000.0;

                fprintf(stderr,
                        "\nClient %d: %lu bytes, time: %.6f seconds\n",
                        i,
                        (unsigned long)byte_counts[i],
                        elapsed);

                remove_client(&items[i]);

            } else if (errno != EINTR) {
                remove_client(&items[i]);
            }
        }

        items[i].revents = 0;
    }
}

int main(void)
{
    setup_signals();

    int listener = create_listener();

    if (listener == -1)
        return EXIT_FAILURE;

    struct pollfd connections[CLIENT_LIMIT + 1];
    initialize_poll(connections);

    connections[0].fd = listener;
    connections[0].events = POLLIN;

    printf("Server 31 listening on %s\n", SOCKET_PATH);
    fflush(stdout);

    while (server_active) {
        int count = poll(connections, CLIENT_LIMIT + 1, -1);

        if (count == -1) {
            if (errno == EINTR)
                continue;

            perror("poll");
            break;
        }

        if (connections[0].revents & POLLIN)
            accept_client(listener, connections);

        process_clients(connections);
    }

    for (int i = 1; i <= CLIENT_LIMIT; i++) {
        if (connections[i].fd != -1)
            close(connections[i].fd);
    }

    close(listener);
    unlink(SOCKET_PATH);

    return EXIT_SUCCESS;
}

