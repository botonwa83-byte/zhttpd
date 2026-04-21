#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

config_t g_config;

void config_init(void) {
    g_config.port = DEFAULT_PORT;
    g_config.threads = DEFAULT_THREADS;
    strcpy(g_config.root, "./");
    g_config.use_sendfile = 1;
    g_config.use_mmap = 0;
    g_config.enable_gzip = 0;
    g_config.enable_keepalive = 1;
    g_config.max_keepalive = 100;
}

void config_parse_file(const char *filename) {
    FILE *fp = fopen(filename, "r");
    if (!fp) {
        return;
    }

    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        // Remove trailing newline
        line[strcspn(line, "\n")] = 0;

        // Skip comments and empty lines
        if (line[0] == '#' || line[0] == '\0') {
            continue;
        }

        // Parse key=value
        char *key = strtok(line, "=");
        char *value = strtok(NULL, "=");

        if (key && value) {
            // Trim whitespace
            while (*key == ' ') key++;
            while (*value == ' ') value++;

            if (strcmp(key, "port") == 0) {
                g_config.port = atoi(value);
            } else if (strcmp(key, "threads") == 0) {
                g_config.threads = atoi(value);
            } else if (strcmp(key, "root") == 0) {
                strncpy(g_config.root, value, MAX_PATH_SIZE - 1);
            } else if (strcmp(key, "sendfile") == 0) {
                g_config.use_sendfile = atoi(value);
            } else if (strcmp(key, "mmap") == 0) {
                g_config.use_mmap = atoi(value);
            } else if (strcmp(key, "gzip") == 0) {
                g_config.enable_gzip = atoi(value);
            } else if (strcmp(key, "keepalive") == 0) {
                g_config.enable_keepalive = atoi(value);
            }
        }
    }

    fclose(fp);
}
