#ifndef CGI_H
#define CGI_H
#include "../request-resolving.h"

HTTPResponse *cgi_handler(HttpRequest *request, char *resolved_path, HTTPHeader *header);

#endif //CGI_H
