#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

#define MAX_EVENTS 1024
#define MAX_REQUEST_SIZE 10485760  // 10MB
#define MAX_PATH_SIZE 4096
#define MAX_HEADER_SIZE 8192

#define DEFAULT_PORT 8080
#define DEFAULT_THREADS 4

typedef struct {
    uint16_t port;
    int threads;
    char root[MAX_PATH_SIZE];
    int use_sendfile;
    int use_mmap;
    int enable_gzip;
    int enable_keepalive;
    int max_keepalive;
} config_t;

extern config_t g_config;

void config_init(void);
void config_parse_file(const char *filename);

#endif
