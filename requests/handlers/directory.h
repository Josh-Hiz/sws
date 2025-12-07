#ifndef DIRECTORY_H
#define DIRECTORY_H
#include "../request-resolving.h"

HTTPResponse *directory_handler(HttpRequest *request, char *resolved_path,
                                HTTPHeader *header);

#endif // DIRECTORY_H
