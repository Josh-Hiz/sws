#ifndef FILE_H
#define FILE_H
#include "../request-resolving.h"

HTTPResponse *file_handler(HttpRequest *request, char *resolved_path,
                           HTTPHeader *header);

#endif // FILE_H
