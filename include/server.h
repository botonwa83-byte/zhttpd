#ifndef SERVER_H
#define SERVER_H

#include <stdint.h>
#include <stddef.h>

typedef struct client {
    int fd;
    int keepalive;
    uint64_t bytes_sent;
    uint64_t bytes_received;
} client_t;

typedef struct worker {
    int id;
    int epfd;
    int listen_fd;
    uint64_t connections;
    uint64_t requests;
} worker_t;

int server_create(uint16_t port);
int server_accept(int listen_fd);
int server_start(void);
void server_stop(void);

#endif
