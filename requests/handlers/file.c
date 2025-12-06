#include "file.h"

#include <stddef.h>
#include <stdio.h>

HTTPResponse *
file_handler(HttpRequest *request, char *resolved_path)
{
    fprintf(stderr, "file_handler called\n");

    (void)request;
    return NULL; 
}
