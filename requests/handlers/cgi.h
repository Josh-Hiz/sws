#ifndef CGI_H
#define CGI_H
#include "../request-resolving.h"

HTTPResponse *cgi_handler(HttpRequest *request);

#endif //CGI_H
