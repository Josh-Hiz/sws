#ifndef _LOGGING_H_
#define _LOGGING_H_

#include <stdbool.h>

bool init_logging_file(const char *filename);
bool init_logging_stdout(void);
void cleanup_logging(void);

void log_message(const char *message);
void log_request(const char *client_ip, const char *timestamp,
                 const char *request_line, int status_code, int response_size);


#endif /* _LOGGING_H_ */
