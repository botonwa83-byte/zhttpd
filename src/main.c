#include "config.h"
#include "server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>

static void print_usage(const char *prog) {
    printf("zhttpd - Zero-Copy HTTP File Server\n\n");
    printf("Usage: %s [OPTIONS]\n\n", prog);
    printf("Options:\n");
    printf("  -p, --port PORT       Listen on port (default: 8080)\n");
    printf("  -r, --root DIR        Document root directory (default: ./)\n");
    printf("  -t, --threads N       Number of worker threads (default: 4)\n");
    printf("  -c, --config FILE     Load configuration file\n");
    printf("  --no-sendfile         Disable sendfile optimization\n");
    printf("  --enable-mmap         Enable mmap for file serving\n");
    printf("  --enable-gzip         Enable gzip compression\n");
    printf("  -h, --help            Show this help message\n");
    printf("\nExamples:\n");
    printf("  %s -p 8080 -r /var/www\n", prog);
    printf("  %s -c /etc/zhttpd.conf\n", prog);
}

static void print_version(void) {
    printf("zhttpd version 1.0.0\n");
    printf("High-performance zero-copy HTTP file server\n");
}

int main(int argc, char *argv[]) {
    // Initialize config
    config_init();

    // Parse command line arguments
    static struct option long_options[] = {
        {"port",        required_argument, 0, 'p'},
        {"root",        required_argument, 0, 'r'},
        {"threads",     required_argument, 0, 't'},
        {"config",      required_argument, 0, 'c'},
        {"no-sendfile", no_argument,       0,  1000},
        {"enable-mmap", no_argument,       0,  1001},
        {"enable-gzip", no_argument,       0,  1002},
        {"help",        no_argument,       0, 'h'},
        {"version",     no_argument,       0, 'v'},
        {0, 0, 0, 0}
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "p:r:t:c:hv",
                            long_options, NULL)) != -1) {
        switch (opt) {
            case 'p':
                g_config.port = atoi(optarg);
                if (g_config.port <= 0 || g_config.port > 65535) {
                    fprintf(stderr, "Error: Invalid port number\n");
                    return 1;
                }
                break;
            case 'r':
                strncpy(g_config.root, optarg, MAX_PATH_SIZE - 1);
                break;
            case 't':
                g_config.threads = atoi(optarg);
                if (g_config.threads <= 0) {
                    fprintf(stderr, "Error: Invalid thread count\n");
                    return 1;
                }
                break;
            case 'c':
                config_parse_file(optarg);
                break;
            case 1000:
                g_config.use_sendfile = 0;
                break;
            case 1001:
                g_config.use_mmap = 1;
                break;
            case 1002:
                g_config.enable_gzip = 1;
                break;
            case 'h':
                print_usage(argv[0]);
                return 0;
            case 'v':
                print_version();
                return 0;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }

    // Validate root directory
    if (access(g_config.root, R_OK) != 0) {
        fprintf(stderr, "Error: Cannot access root directory: %s\n",
                g_config.root);
        return 1;
    }

    // Start server
    if (server_start() < 0) {
        fprintf(stderr, "Error: Failed to start server\n");
        return 1;
    }

    return 0;
}
