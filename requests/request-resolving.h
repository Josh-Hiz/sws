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

HTTPResponse *generate_response(int status_code, char *reason_text, char *body, int body_length);

#endif //REQUEST_RESOLVING_H
