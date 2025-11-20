#ifndef LOGGING_H
#define LOGGING_H

#include <stdbool.h>

bool init_logging_file(char *filename);
bool init_logging_stdout();
void cleanup_logging();

void log_message(const char *message);
void log_request(const char *client_ip, const char *timestamp,
                 const char *request_line, int status_code, int response_size);


#endif // LOGGING_H
