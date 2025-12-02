#ifndef REQUEST_RESOLVING_H
#define REQUEST_RESOLVING_H

#include "../request-parsing.h"

typedef struct HTTPResponse
{
    int status_code;
    char *reason_text;
    char *body;
    int body_length;
} HTTPResponse;

HTTPResponse *resolve_request(HttpRequest *request);

#endif //REQUEST_RESOLVING_H
