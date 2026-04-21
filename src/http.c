#include "http.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <errno.h>

#ifdef __linux__
#include <sys/sendfile.h>
#endif

typedef struct {
    const char *ext;
    const char *mime;
} mime_type_t;

static const mime_type_t mime_types[] = {
    {".html", "text/html"},
    {".htm",  "text/html"},
    {".css",  "text/css"},
    {".js",   "application/javascript"},
    {".json", "application/json"},
    {".png",  "image/png"},
    {".jpg",  "image/jpeg"},
    {".jpeg", "image/jpeg"},
    {".gif",  "image/gif"},
    {".svg",  "image/svg+xml"},
    {".ico",  "image/x-icon"},
    {".txt",  "text/plain"},
    {".pdf",  "application/pdf"},
    {".zip",  "application/zip"},
    {".xml",  "application/xml"},
    {NULL,    "application/octet-stream"}
};

void http_request_init(http_request_t *req) {
    memset(req, 0, sizeof(http_request_t));
    req->method = HTTP_UNKNOWN;
}

int http_request_parse(const char *data, size_t len, http_request_t *req) {
    char line[512];
    const char *p = data;
    const char *end = data + len;

    // Parse request line
    size_t line_len = 0;
    while (p < end && *p != '\r' && *p != '\n' && line_len < sizeof(line) - 1) {
        line[line_len++] = *p++;
    }
    line[line_len] = '\0';

    // Skip CRLF
    if (p < end && *p == '\r') p++;
    if (p < end && *p == '\n') p++;

    // Parse method
    char method_str[16];
    char path_str[256];
    if (sscanf(line, "%15s %255s %15s", method_str, path_str, req->version) != 3) {
        return -1;
    }

    // Parse method
    if (strcmp(method_str, "GET") == 0) {
        req->method = HTTP_GET;
    } else if (strcmp(method_str, "POST") == 0) {
        req->method = HTTP_POST;
    } else if (strcmp(method_str, "PUT") == 0) {
        req->method = HTTP_PUT;
    } else if (strcmp(method_str, "DELETE") == 0) {
        req->method = HTTP_DELETE;
    } else if (strcmp(method_str, "HEAD") == 0) {
        req->method = HTTP_HEAD;
    } else if (strcmp(method_str, "OPTIONS") == 0) {
        req->method = HTTP_OPTIONS;
    }

    // Parse path and query
    char *query_start = strchr(path_str, '?');
    if (query_start) {
        *query_start = '\0';
        strncpy(req->path, path_str, sizeof(req->path) - 1);
        strncpy(req->query, query_start + 1, sizeof(req->query) - 1);
    } else {
        strncpy(req->path, path_str, sizeof(req->path) - 1);
    }

    // Parse headers
    req->header_count = 0;
    while (p < end && req->header_count < HTTP_MAX_HEADERS) {
        line_len = 0;
        while (p < end && *p != '\r' && *p != '\n' && line_len < sizeof(line) - 1) {
            line[line_len++] = *p++;
        }
        line[line_len] = '\0';

        // Skip CRLF
        if (p < end && *p == '\r') p++;
        if (p < end && *p == '\n') p++;

        // Empty line = end of headers
        if (line_len == 0) {
            break;
        }

        // Parse header
        char *name = strtok(line, ":");
        char *value = strtok(NULL, ":");

        if (name && value) {
            // Trim whitespace
            while (*value == ' ') value++;

            req->headers[req->header_count].name = strdup(name);
            req->headers[req->header_count].value = strdup(value);
            req->header_count++;

            // Parse Range header
            if (strcasecmp(name, "Range") == 0) {
                if (sscanf(value, "bytes=%lu-%lu",
                          &req->range_start, &req->range_end) == 2) {
                    req->has_range = 1;
                } else if (sscanf(value, "bytes=%lu-",
                               &req->range_start) == 1) {
                    req->has_range = 1;
                }
            }
        }
    }

    return 0;
}

void http_request_free(http_request_t *req) {
    for (int i = 0; i < req->header_count; i++) {
        free(req->headers[i].name);
        free(req->headers[i].value);
    }
}

void http_response_init(http_response_t *resp) {
    memset(resp, 0, sizeof(http_response_t));
    http_response_set_status(resp, 200);
}

void http_response_set_status(http_response_t *resp, int status_code) {
    resp->status_code = status_code;
    strncpy(resp->reason, http_status_string(status_code), sizeof(resp->reason) - 1);
}

void http_response_add_header(http_response_t *resp, const char *name, const char *value) {
    if (resp->header_count >= HTTP_MAX_HEADERS) {
        return;
    }

    resp->headers[resp->header_count].name = strdup(name);
    resp->headers[resp->header_count].value = strdup(value);
    resp->header_count++;
}

int http_response_build(http_response_t *resp, char *buf, size_t bufsize) {
    int offset = 0;

    // Status line
    offset += snprintf(buf + offset, bufsize - offset,
                      "HTTP/1.1 %d %s\r\n",
                      resp->status_code, resp->reason);

    // Headers
    for (int i = 0; i < resp->header_count; i++) {
        offset += snprintf(buf + offset, bufsize - offset,
                          "%s: %s\r\n",
                          resp->headers[i].name,
                          resp->headers[i].value);
    }

    // End of headers
    offset += snprintf(buf + offset, bufsize - offset, "\r\n");

    return offset;
}

void http_response_free(http_response_t *resp) {
    for (int i = 0; i < resp->header_count; i++) {
        free(resp->headers[i].name);
        free(resp->headers[i].value);
    }
}

const char *http_status_string(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 206: return "Partial Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 416: return "Range Not Satisfiable";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 503: return "Service Unavailable";
        default:  return "Unknown";
    }
}

const char *http_get_mime_type(const char *path) {
    const char *ext = strrchr(path, '.');
    if (!ext) {
        return "application/octet-stream";
    }

    for (int i = 0; mime_types[i].ext; i++) {
        if (strcasecmp(ext, mime_types[i].ext) == 0) {
            return mime_types[i].mime;
        }
    }

    return "application/octet-stream";
}
