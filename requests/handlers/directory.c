#include "directory.h"

#include <stddef.h>
#include <stdio.h>

HTTPResponse *
directory_handler(HttpRequest *request)
{
    fprintf(stderr, "directory_handler called\n");

    (void)request;
    return NULL; // TODO: implement
}
