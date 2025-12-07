#ifndef REQUEST_RESOLVING_H
#define REQUEST_RESOLVING_H

#include "../request-parsing.h"

typedef struct HTTPResponse {
    int status_code;
    char *reason_text;
    char *body;
    int body_length;
    char *last_modified_time;
} HTTPResponse;

typedef struct HTTPHeader {
    char *content_type;
    char *last_modified;
} HTTPHeader;

HTTPResponse *resolve_request(HttpRequest *request, HTTPHeader *header);

HTTPResponse *generate_response(int status_code, char *reason_text, char *body,
                                int body_length);

#endif // REQUEST_RESOLVING_H
