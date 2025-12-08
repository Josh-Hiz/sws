#include "request-resolving.h"

#include <sys/stat.h>
#include <limits.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../config-state.h"
#include "../request-parsing.h"
#include "handlers/cgi.h"
#include "handlers/directory.h"
#include "handlers/file.h"

HTTPResponse *
generate_response(int status_code, char *reason_text, char *body,
                  int body_length)
{
    HTTPResponse *resp = (HTTPResponse *)malloc(sizeof(HTTPResponse));
    if (!resp) {
        return NULL;
    }
    resp->status_code = status_code;
    resp->reason_text = reason_text;
    resp->body = body;
    resp->body_length = body_length;
    return resp;
}

/**
 * Check if the path is a directory by looking at the filesystem.
 * Returns 1 if it's a directory, 0 otherwise, -1 on error.
 */
static int
is_directory_request(const char *path)
{
    if (!path) {
        return -1;
    }

    struct stat st;
    if (stat(path, &st) == -1) {
        // File doesn't exist or can't be accessed
        return -1;
    }

    return S_ISDIR(st.st_mode) ? 1 : 0;
}

/**
 * Checks if the resolved path is a regular file.
 * Returns 1 if it's a regular file, 0 otherwise, -1 on error.
 */
static int
is_file_request(const char *path)
{
    if (!path) {
        return -1;
    }

    struct stat st;
    if (stat(path, &st) == -1) {
        // File doesn't exist or can't be accessed
        return -1;
    }

    return S_ISREG(st.st_mode) ? 1 : 0;
}

/**
 * Resolves a req URI to an absolute filesystem path.
 * Returns a newly allocated string with the resolved path, or NULL on error.
 */
static char *
resolve_path(const char *uri, int *is_cgi)
{
    if (!uri || strlen(uri) == 0) {
        return NULL;
    }

    char *resolved = NULL;
    const char *base_dir = NULL;
    const char *relative_path = uri;
    char *uri_copy = NULL;
    char *query_start;

    *is_cgi = 0;

    uri_copy = strdup(uri);
    if (!uri_copy) {
        return NULL;
    }
    query_start = strchr(uri_copy, '?');
    if (query_start) {
        *query_start = '\0';
    }
    relative_path = uri_copy;

    // resolve path to user directories
    if (uri_copy[0] == '/' && uri_copy[1] == '~') {
        const char *slash = strchr(uri_copy + 2, '/');
        size_t username_len;

        if (slash) {
            username_len = slash - (uri_copy + 1);
            relative_path = slash + 1; // Path after /~username/
        } else {
            username_len = strlen(uri_copy + 1);
            relative_path = ""; // Just ~username, no path
        }

        if (username_len == 0) {
            free(uri_copy);
            return NULL; // Invalid: just "~" or "~/"
        }

        // Extract username
        char username[256];
        if (username_len >= sizeof(username)) {
            free(uri_copy);
            return NULL; // Username too long
        }
        strncpy(username, uri_copy + 2, username_len);
        username[username_len] = '\0';

        // Build path as /home/<username>/sws/<relative_path>
        resolved = (char *)malloc(PATH_MAX);
        if (!resolved) {
            free(uri_copy);
            return NULL;
        }
        snprintf(resolved, PATH_MAX, "/home/%s/sws/%s", username,
                 relative_path);
        free(uri_copy);
        return resolved;
    }

    // resolve path to cgi requests
    if (strncmp(uri_copy, "/cgi-bin/", 9) == 0) {
        if (!g_state.c) {
            free(uri_copy);
            return NULL; // CGI not enabled
        }
        *is_cgi = 1;
        base_dir = g_state.c;
        relative_path = uri_copy + 9; // Skip "/cgi-bin/"
    } else {
        // Regular file request
        base_dir = g_state.dir;
        relative_path = uri_copy;

        // Skip leading slash for relative path
        if (relative_path[0] == '/') {
            relative_path++;
        }
    }

    // Allocate sapce for resolved path
    resolved = (char *)malloc(PATH_MAX);
    if (!resolved) {
        free(uri_copy);
        return NULL;
    }

    // Build the full path
    snprintf(resolved, PATH_MAX, "%s/%s", base_dir, relative_path);

    // Normalize the path (resolve .. and . components)
    char *normalized = realpath(resolved, NULL);
    free(resolved);
    free(uri_copy);

    if (!normalized) {
        return NULL; // Path doesn't exist or can't be resolved
    }

    // ensure the resolved path is still under base_dir
    // to prevent directory traversal like /../../../etc/passwd
    char *real_base = realpath(base_dir, NULL);
    if (!real_base) {
        free(normalized);
        return NULL;
    }

    size_t base_len = strlen(real_base);
    if (strncmp(normalized, real_base, base_len) != 0 ||
        (normalized[base_len] != '/' && normalized[base_len] != '\0')) {
        // path escapes the base directory
        free(normalized);
        free(real_base);
        return NULL;
    }

    free(real_base);
    return normalized;
}

/**
 * Validates and resolves the http request by routing it to the cgi handler,
 * directory listing handler, or simple file handler.
 */
HTTPResponse *
resolve_request(HttpRequest *request, HTTPHeader *header)
{
    if (!request) {
        return generate_response(400, "Bad Request", NULL, 0);
    }

    // validate method
    if (request->method != GET && request->method != HEAD) {
        return generate_response(405, "Method Not Allowed", NULL, 0);
    }

    // check we have a URI
    const char *uri = request->uri;
    if (!uri || strlen(uri) == 0) {
        return generate_response(400, "Bad Request", NULL, 0);
    }

    HTTPResponse *response;
    int is_cgi = 0;

    // resolve the URI to an actual filesystem path
    char *resolved_path = resolve_path(uri, &is_cgi);

    // route to appropriate handler based on path type
    if (is_cgi) {
        response = cgi_handler(request, resolved_path, header);
    } else {
        int dir_check = is_directory_request(resolved_path);
        int file_check = is_file_request(resolved_path);

        if (dir_check == 1) {
            response = directory_handler(request, resolved_path, header);
        } else if (file_check == 1) {
            response = file_handler(request, resolved_path, header);
        } else if (dir_check == -1 || file_check == -1) {
            // path doesn't exist or can't be accessed
            response = generate_response(404, "Not Found", NULL, 0);
        } else {
            // not regular file nor dir (maybe special file?)
            response = generate_response(403, "Forbidden", NULL, 0);
        }
    }

    free(resolved_path);

    // Handle null response from handlers, shouldn't happen... but just in case
    if (!response) {
        return generate_response(500, "Internal Server Error", NULL, 0);
    }
    return response;
}
