#include "logging.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Logging configuration vars, defaults to no logging */
char *log_path = NULL;
bool use_stdout = false;

/**
 * Sets up the logging to write to the specified file.
 *
 * If the file cannot be opened or the filename is NULL, returns false and sets
 * errno. On success, returns true.
 */
bool
init_logging_file(char *filename)
{
    if (filename == NULL) {
        errno = EINVAL;
        return false;
    }

    log_path = strdup(filename);
    if (log_path == NULL) {
        return false;
    }

    use_stdout = false;
    return true;
}

/**
 * Sets up logging to write to stdout.
 */
bool
init_logging_stdout()
{
    use_stdout = true;
    if (log_path != NULL) {
        free(log_path);
        log_path = NULL;
    }
    return true;
}

/**
 * Cleans up logging resources.
 */
void
cleanup_logging()
{
    if (log_path != NULL) {
        free(log_path);
        log_path = NULL;
    }
    use_stdout = false;
}

/**
 * Logs a message to the log destination. The message is ignored if no log
 * destination is set.
 */
void
log_message(const char *message)
{
    if (message == NULL) {
        return;
    }

    /* We have no logging, ignores message */
    if (!use_stdout && log_path == NULL) {
        return;
    }

    if (use_stdout) {
        fprintf(stdout, "%s\n", message);
        fflush(stdout);
    } else {
        FILE *file = fopen(log_path, "a");
        if (file != NULL) {
            fprintf(file, "%s\n", message);
            fclose(file);
        }
    }
}

/**
 * Log an HTTP request w/ the modified apache common format: `%a %t "%r" %>s %b`
 */
void
log_request(const char *client_ip, const char *timestamp,
            const char *request_line, int status_code, int response_size)
{
    if (client_ip == NULL || timestamp == NULL || request_line == NULL) {
        return;
    }

    /* We have no logging, ignores message */
    if (!use_stdout && log_path == NULL) {
        return;
    }

    if (use_stdout) {
        fprintf(stdout, "%s %s \"%s\" %d %d\n", client_ip, timestamp,
                request_line, status_code, response_size);
        fflush(stdout);
    } else {
        FILE *file = fopen(log_path, "a");
        if (file != NULL) {
            fprintf(file, "%s %s \"%s\" %d %d\n", client_ip, timestamp,
                    request_line, status_code, response_size);
            fclose(file);
        }
    }
}
