#include "server.h"
#include "http.h"
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <signal.h>
#include <pthread.h>

#ifdef __linux__
#include <sys/epoll.h>
#include <sys/sendfile.h>
#else
#include <sys/event.h>
#endif

static volatile int g_running = 1;
static int g_listen_fd = -1;

static void signal_handler(int sig) {
    (void)sig;
    g_running = 0;
}

static int set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) {
        return -1;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static int set_socket_options(int fd) {
    int opt = 1;

    // Reuse address
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        return -1;
    }

    // Disable Nagle algorithm
    if (setsockopt(fd, IPPROTO_TCP, 0x1, &opt, sizeof(opt)) < 0) {
        return -1;
    }

    // Receive buffer size
    int rcvbuf = 262144;  // 256KB
    if (setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf)) < 0) {
        return -1;
    }

    // Send buffer size
    int sndbuf = 262144;  // 256KB
    if (setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf)) < 0) {
        return -1;
    }

    return 0;
}

int server_create(uint16_t port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }

    if (set_socket_options(fd) < 0) {
        perror("setsockopt");
        close(fd);
        return -1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(fd);
        return -1;
    }

    if (listen(fd, 1024) < 0) {
        perror("listen");
        close(fd);
        return -1;
    }

    if (set_nonblocking(fd) < 0) {
        perror("fcntl");
        close(fd);
        return -1;
    }

    g_listen_fd = fd;
    return fd;
}

int server_accept(int listen_fd) {
    struct sockaddr_in addr;
    socklen_t addrlen = sizeof(addr);

    int fd = accept(listen_fd, (struct sockaddr*)&addr, &addrlen);
    if (fd < 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            perror("accept");
        }
        return -1;
    }

    if (set_nonblocking(fd) < 0) {
        perror("fcntl");
        close(fd);
        return -1;
    }

    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &addr.sin_addr, ip, sizeof(ip));
    printf("New connection from %s:%d\n", ip, ntohs(addr.sin_port));

    return fd;
}

#ifdef __linux__
static int send_file(int sockfd, int filefd, off_t offset, size_t size) {
    off_t sent = 0;
    while (sent < size) {
        ssize_t n = sendfile(sockfd, filefd, &offset, size - sent);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            return -1;
        }
        sent += n;
    }
    return 0;
}
#else
static int send_file(int sockfd, int filefd, off_t offset, size_t size) {
    // macOS doesn't have sendfile, use read/write
    off_t current_offset = offset;
    off_t sent = 0;
    char buffer[8192];
    
    lseek(filefd, offset, SEEK_SET);
    
    while (sent < size) {
        size_t to_read = size - sent;
        if (to_read > sizeof(buffer)) {
            to_read = sizeof(buffer);
        }
        
        ssize_t n = read(filefd, buffer, to_read);
        if (n <= 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            return -1;
        }
        
        ssize_t written = send(sockfd, buffer, n, 0);
        if (written <= 0) {
            return -1;
        }
        
        sent += written;
    }
    
    return 0;
}
#endif

static void handle_request(int fd) {
    char buffer[8192];
    ssize_t n = recv(fd, buffer, sizeof(buffer) - 1, 0);

    if (n <= 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            close(fd);
        }
        return;
    }

    buffer[n] = '\0';

    http_request_t req;
    http_request_init(&req);

    if (http_request_parse(buffer, n, &req) < 0) {
        // Bad request
        http_request_free(&req);
        const char *bad = "HTTP/1.1 400 Bad Request\r\n\r\n";
        send(fd, bad, strlen(bad), 0);
        return;
    }

    printf("Request: %s %s\n",
           req.method == HTTP_GET ? "GET" : "OTHER",
           req.path);

    // Build file path
    char filepath[512];
    snprintf(filepath, sizeof(filepath), "%s%s", g_config.root, req.path);

    // Security check: prevent directory traversal
    if (strstr(filepath, "..") != NULL) {
        http_response_t resp;
        http_response_init(&resp);
        http_response_set_status(&resp, 403);

        char header[512];
        int header_len = http_response_build(&resp, header, sizeof(header));
        send(fd, header, header_len, 0);

        http_response_free(&resp);
        http_request_free(&req);
        return;
    }

    // Get file info
    struct stat st;
    if (stat(filepath, &st) < 0) {
        // File not found
        http_response_t resp;
        http_response_init(&resp);
        http_response_set_status(&resp, 404);

        const char *not_found = "<html><body><h1>404 Not Found</h1></body></html>";

        http_response_add_header(&resp, "Content-Type", "text/html");
        http_response_add_header(&resp, "Content-Length", "46");

        char header[512];
        int header_len = http_response_build(&resp, header, sizeof(header));
        send(fd, header, header_len, 0);
        send(fd, not_found, strlen(not_found), 0);

        http_response_free(&resp);
        http_request_free(&req);
        return;
    }

    // Handle directory
    if (S_ISDIR(st.st_mode)) {
        // Try index.html
        char index_path[512];
        snprintf(index_path, sizeof(index_path), "%s/index.html", filepath);

        struct stat st_index;
        if (stat(index_path, &st_index) == 0 && S_ISREG(st_index.st_mode)) {
            strncpy(filepath, index_path, sizeof(filepath));
            memcpy(&st, &st_index, sizeof(st));
        } else {
            // Directory listing (simplified)
            http_response_t resp;
            http_response_init(&resp);
            http_response_set_status(&resp, 200);

            char listing[4096];
            int listing_len = snprintf(listing, sizeof(listing),
                "<html><body><h1>Directory Listing</h1><ul><li><a href=\"../\">..</a></li></ul></body></html>");

            http_response_add_header(&resp, "Content-Type", "text/html");
            char len_str[32];
            snprintf(len_str, sizeof(len_str), "%d", listing_len);
            http_response_add_header(&resp, "Content-Length", len_str);

            char header[512];
            int header_len = http_response_build(&resp, header, sizeof(header));
            send(fd, header, header_len, 0);
            send(fd, listing, listing_len, 0);

            http_response_free(&resp);
            http_request_free(&req);
            return;
        }
    }

    // Open file
    int filefd = open(filepath, O_RDONLY);
    if (filefd < 0) {
        http_request_free(&req);
        return;
    }

    // Calculate range
    uint64_t start = 0;
    uint64_t end = st.st_size - 1;
    int is_partial = 0;

    if (req.has_range) {
        start = req.range_start;
        if (req.range_end > 0) {
            end = req.range_end;
        }
        if (start >= st.st_size) {
            http_response_t resp;
            http_response_init(&resp);
            http_response_set_status(&resp, 416);

            char header[512];
            int header_len = http_response_build(&resp, header, sizeof(header));
            send(fd, header, header_len, 0);

            close(filefd);
            http_response_free(&resp);
            http_request_free(&req);
            return;
        }
        is_partial = 1;
    }

    uint64_t content_length = end - start + 1;

    // Build response
    http_response_t resp;
    http_response_init(&resp);
    http_response_set_status(&resp, is_partial ? 206 : 200);

    http_response_add_header(&resp, "Content-Type", http_get_mime_type(filepath));

    char content_len[64];
    snprintf(content_len, sizeof(content_len), "%lu", content_length);
    http_response_add_header(&resp, "Content-Length", content_len);

    http_response_add_header(&resp, "Accept-Ranges", "bytes");

    if (is_partial) {
        char range_header[128];
        snprintf(range_header, sizeof(range_header),
                 "bytes %lu-%lu/%lu", start, end, (uint64_t)st.st_size);
        http_response_add_header(&resp, "Content-Range", range_header);
    }

    // Send headers
    char header[2048];
    int header_len = http_response_build(&resp, header, sizeof(header));
    send(fd, header, header_len, 0);

    // Send file
    if (g_config.use_sendfile) {
        // Seek to start position
        if (lseek(filefd, start, SEEK_SET) < 0) {
            perror("lseek");
        }
        send_file(fd, filefd, start, content_length);
    } else {
        // Read and send manually
        char filebuf[8192];
        lseek(filefd, start, SEEK_SET);
        uint64_t remaining = content_length;

        while (remaining > 0) {
            size_t to_read = remaining > sizeof(filebuf) ? sizeof(filebuf) : remaining;
            ssize_t bytes_read = read(filefd, filebuf, to_read);

            if (bytes_read <= 0) {
                break;
            }

            send(fd, filebuf, bytes_read, 0);
            remaining -= bytes_read;
        }
    }

    close(filefd);
    http_response_free(&resp);
    http_request_free(&req);
}

#ifdef __linux__
static void* worker_thread(void *arg) {
    int worker_id = *(int*)arg;
    free(arg);

    printf("Worker %d started\n", worker_id);

    int epfd = epoll_create1(0);
    if (epfd < 0) {
        perror("epoll_create1");
        return NULL;
    }

    // Add listen socket to epoll
    struct epoll_event ev;
    ev.events = EPOLLIN | EPOLLET;
    ev.data.fd = g_listen_fd;
    epoll_ctl(epfd, EPOLL_CTL_ADD, g_listen_fd, &ev);

    struct epoll_event events[MAX_EVENTS];

    while (g_running) {
        int nfds = epoll_wait(epfd, events, MAX_EVENTS, 100);

        for (int i = 0; i < nfds; i++) {
            if (events[i].data.fd == g_listen_fd) {
                // Accept new connections
                while (1) {
                    int fd = server_accept(g_listen_fd);
                    if (fd < 0) {
                        break;
                    }

                    // Add to epoll
                    ev.events = EPOLLIN | EPOLLET | EPOLLONESHOT;
                    ev.data.fd = fd;
                    epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);
                }
            } else {
                // Handle client request
                int fd = events[i].data.fd;
                handle_request(fd);

                // Remove from epoll and close
                epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                close(fd);
            }
        }
    }

    close(epfd);
    printf("Worker %d stopped\n", worker_id);
    return NULL;
}
#else
// macOS kqueue implementation
static void* worker_thread(void *arg) {
    int worker_id = *(int*)arg;
    free(arg);

    printf("Worker %d started\n", worker_id);

    int kq = kqueue();
    if (kq < 0) {
        perror("kqueue");
        return NULL;
    }

    // Add listen socket to kqueue
    struct kevent ev;
    EV_SET(&ev, g_listen_fd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
    kevent(kq, &ev, 1, NULL, 0, NULL);

    struct kevent events[MAX_EVENTS];

    while (g_running) {
        struct timespec timeout = {0, 100000000};  // 100ms
        int nev = kevent(kq, NULL, 0, events, MAX_EVENTS, &timeout);

        for (int i = 0; i < nev; i++) {
            if (events[i].ident == g_listen_fd) {
                // Accept new connections
                while (1) {
                    int fd = server_accept(g_listen_fd);
                    if (fd < 0) {
                        break;
                    }

                    // Add to kqueue
                    EV_SET(&ev, fd, EVFILT_READ, EV_ADD | EV_ENABLE | EV_ONESHOT, 0, 0, NULL);
                    kevent(kq, &ev, 1, NULL, 0, NULL);
                }
            } else {
                // Handle client request
                int fd = events[i].ident;
                handle_request(fd);

                // Remove from kqueue and close
                EV_SET(&ev, fd, EVFILT_READ, EV_DELETE, 0, 0, NULL);
                kevent(kq, &ev, 1, NULL, 0, NULL);
                close(fd);
            }
        }
    }

    close(kq);
    printf("Worker %d stopped\n", worker_id);
    return NULL;
}
#endif

int server_start(void) {
    // Setup signal handlers
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    signal(SIGPIPE, SIG_IGN);

    // Create listen socket
    int listen_fd = server_create(g_config.port);
    if (listen_fd < 0) {
        return -1;
    }

    printf("Server listening on port %d\n", g_config.port);
    printf("Serving directory: %s\n", g_config.root);
    printf("Using %d worker threads\n", g_config.threads);
    printf("Sendfile: %s\n", g_config.use_sendfile ? "enabled" : "disabled");
    printf("\nPress Ctrl+C to stop\n\n");

    // Create worker threads
    pthread_t *threads = malloc(sizeof(pthread_t) * g_config.threads);
    if (!threads) {
        close(listen_fd);
        return -1;
    }

    for (int i = 0; i < g_config.threads; i++) {
        int *worker_id = malloc(sizeof(int));
        *worker_id = i;
        pthread_create(&threads[i], NULL, worker_thread, worker_id);
    }

    // Wait for threads
    for (int i = 0; i < g_config.threads; i++) {
        pthread_join(threads[i], NULL);
    }

    free(threads);
    close(listen_fd);
    g_listen_fd = -1;

    printf("\nServer stopped\n");
    return 0;
}

void server_stop(void) {
    g_running = 0;
    if (g_listen_fd >= 0) {
        close(g_listen_fd);
        g_listen_fd = -1;
    }
}
