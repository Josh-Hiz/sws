#include "directory.h"

#include <stddef.h>
#include <stdio.h>

HTTPResponse *
directory_handler(HttpRequest *request, char *resolved_path)
{
    fprintf(stderr, "directory_handler called\n");

    (void)request;
    return NULL;
}
