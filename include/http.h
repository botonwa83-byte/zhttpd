#ifndef HTTP_H
#define HTTP_H

#include <stdint.h>
#include <stddef.h>

#define HTTP_MAX_HEADERS 32

typedef struct {
    char *name;
    char *value;
} http_header_t;

typedef enum {
    HTTP_GET,
    HTTP_POST,
    HTTP_PUT,
    HTTP_DELETE,
    HTTP_HEAD,
    HTTP_OPTIONS,
    HTTP_UNKNOWN
} http_method_t;

typedef struct {
    http_method_t method;
    char path[256];
    char query[256];
    http_header_t headers[HTTP_MAX_HEADERS];
    int header_count;
    uint64_t range_start;
    uint64_t range_end;
    int has_range;
    char version[16];
} http_request_t;

typedef struct {
    int status_code;
    char reason[128];
    http_header_t headers[HTTP_MAX_HEADERS];
    int header_count;
} http_response_t;

void http_request_init(http_request_t *req);
int http_request_parse(const char *data, size_t len, http_request_t *req);
void http_request_free(http_request_t *req);

void http_response_init(http_response_t *resp);
void http_response_set_status(http_response_t *resp, int status_code);
void http_response_add_header(http_response_t *resp, const char *name, const char *value);
int http_response_build(http_response_t *resp, char *buf, size_t bufsize);
void http_response_free(http_response_t *resp);

const char *http_status_string(int status);
const char *http_get_mime_type(const char *path);

#endif
