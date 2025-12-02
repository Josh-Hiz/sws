#include "file.h"

#include <stddef.h>
#include <stdio.h>

HTTPResponse *
file_handler(HttpRequest *request)
{
    fprintf(stderr, "file_handler called\n");

    (void)request;
    return NULL; // TODO: implement
}
