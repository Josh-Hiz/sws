#include "request-parsing.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
 * set_request_field : this routine set one of the HttpRequest struct
 * argument request by the char pointer argument str depending on
 * fieldtag
 *
 * Note :
 * 	any other tag will be invalid and will not have any effect,
 * 	request will be unchanged. no string will be allocated if fieldtag
 * 	is invalid
 *
 */
static void
set_request_field(HttpRequest *request, char *str, int fieldtag)
{
    /*
     * If the fieldtag is valid create the string
     * otherwise leave with error.
     */
    if (fieldtag < 3) {
        MethodId methodid = UNKNOWN;
        switch (fieldtag) {
        case METHOD:
            if (strcmp(str, "GET") == 0) {
                methodid = GET;
            } else if (strcmp(str, "HEAD") == 0) {
                methodid = HEAD;
            }
            request->method = methodid;
            break;
        case URI:
        case HTTP_VER:
        case IF_M_DATE: {
            size_t len = 0;
            char *p = str;
            while (*p != '\0') {
                len++;
                p++;
            }

            /*
             * Allocate memory + 1 mempage size of bytes (4096) to be
             * sure malloc internals do to try to optimize memory by
             * re-uzing previous pointers that may hold informations.
             *
             * Many standards use 4096 bytes as a mem page size
             * Note : every other way around this reusage bug has been
             * tested and every each of them failed.
             */
            char *copy = (char *)malloc(len + 4096);
            if (copy == NULL) {
                /* Memory allocation failed */
                break;
            }

            for (size_t i = 0; i < len; i++) {
                copy[i] = str[i];
            }

            /* Null terminate */
            copy[len] = '\0';
            /* Assign to correct field */
            if (fieldtag == URI) {
                request->uri = copy;
            } else if (fieldtag == HTTP_VER) {
                request->http_version = copy;
            } else if (fieldtag == IF_M_DATE) {
                request->if_modified_since_date = copy;
            }
        } break;
        default:
            /* Not reached */
            break;
        }
    }
}

/* parse_request_header : this routine parse the string argument line
 * as it was a request header (more info see RFC1945 section 5.1).
 *
 * return EXIT_SUCCESS (0) on success
 * return EXIT_FAILURE (1) on failure (ill formated request header)
 *
 * Note : Every header that is not If-modified-since are ignored
 * and EXIT_SUCCESS is returned
 */
static int
parse_request_header(HttpRequest *request, char *line, int *pos)
{
    char *end = line;
    char saved = 0;
    char *field = line;
    char *value = NULL;
    char *split = NULL;

    /* place end at the end of the header */
    while (strncmp(end, "\r\n", 2) != 0) {
        end++;
        if (*end == '\0') {
            return EXIT_FAILURE;
        }
    }
    /*
     * skip the crlf (\r\n) and save the next header
     * starting char
     */
    end += 2;
    saved = *end;
    *end = '\0';

    /*
     * place split on the ':' indicating the middle of
     * the header
     */
    split = strchr(field, ':');
    if (split == NULL) {
        return EXIT_FAILURE;
    }
    *split = '\0';

    if (strcmp(field, "If-Modified-Since") == 0) {

        /* place value after the splitting char */
        value = (split + 1);
        /* skip to the value of the header */
        while (strncmp(value, "\r\n", 2) != 0) {
            value++;
        }

        *value = '\0';
        split++;
        /* place the  where we stopped the parsing of the header */
        if (*split != '\0') {
            request->if_modified_since_date = strdup(split);
        }
        split--;
        *value = '\r';
    }
    *split = ':';
    *pos += (end - line);
    *end = saved;

    return EXIT_SUCCESS;
}

/* parse_request_line : this routine parse the string argument line
 * as it was a request line (more info see RFC1945 section 5.1).
 *
 * return EXIT_SUCCESS (0) on success
 * return EXIT_FAILURE (1) on failure (ill formated request line)
 *
 * Note : None
 */
static int
parse_request_line(HttpRequest *request, char *line, int *pos)
{
    int fieldtag = 0;
    char *ptr = line;
    char *token = line;

    while (*ptr != '\0') {
        if (strncmp(ptr, "\r\n", 2) == 0) {
            *ptr = '\0';
            set_request_field(request, token, fieldtag);
            *ptr = '\r';
            *(pos) += 2;
            break;
        }

        if (*ptr == ' ') {
            *ptr = '\0';
            set_request_field(request, token, fieldtag);
            *ptr = ' ';
            fieldtag++;
            token = (ptr + 1);
        }
        *(pos) += 1;
        ptr++;
    }

    /*
     * If we found invalid nb tokens during request line parsing
     * it means the request line was ill formated.
     */
    if (fieldtag <= 1 || fieldtag >= 3) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

/* free_request : this routine free the HttpRequest struct
 * pointed by 'request' pointer.
 *
 * Note : None
 */
void
free_request(HttpRequest *request)
{
    if (request != NULL) {
        if (request->uri) {
            free(request->uri);
        }
        if (request->http_version) {
            free(request->http_version);
        }
        if (request->if_modified_since_date) {
            free(request->if_modified_since_date);
        }
        if (request->client_ip) {
            free(request->client_ip);
        }
        free(request);
    }
}

/* parse_request : this routine create and return an HttpRequest struct
 * by parsing the request received from the client pointed by 'data' pointer
 *
 * Note : if the parser fail to understand the request it return NULL.
 */
HttpRequest *
parse_request(char *data)
{
    int pos = 0;
    HttpRequest *request = calloc(1, sizeof(HttpRequest));

    if (request == NULL) {
        return NULL;
    }

    /* Parse the request line */
    if (parse_request_line(request, data, &pos)) {
        free_request(request);
        return NULL;
    }
    data += pos;

    /* while there is header to parse, parse them */
    while (*data != 0 && (strcmp(data, "\r\n") != 0)) {
        pos = 0;
        if (parse_request_header(request, data, &pos)) {
            free_request(request);
            return NULL;
        }
        data += pos;
    }


    return request;
}

/* Converts MethodId enum to string and returns it. */
char *
get_method(MethodId *ID)
{
    switch (*ID) {
    case GET:
        return "GET";
    case HEAD:
        return "HEAD";
    default:
        return "UNKNOWN";
    }
}
