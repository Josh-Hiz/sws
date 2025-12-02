#include "cgi.h"

#include <stddef.h>
#include <stdio.h>

HTTPResponse *
cgi_handler(HttpRequest *request)
{
    fprintf(stderr, "cgi_handler called\n");

    (void)request;
    return NULL; // TODO: implement
}
