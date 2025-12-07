#include "logging.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* File pointer to hold the open log stream, defaults to no logging */
static FILE *log_fp = NULL;
/* Flag to track if we are logging to stdout (which we shouldn't close) */
static bool use_stdout = false;

/**
 * Sets up the logging to write to the specified file.
 *
 * If the file cannot be opened or the filename is NULL, returns false and sets
 * errno. On success, returns true.
 */
bool
init_logging_file(const char *filename)
{
    if (filename == NULL) {
        errno = EINVAL;
        return false;
    }

    /* If logging was already initialized, clean it up first */
    cleanup_logging();

    log_fp = fopen(filename, "a");
    if (log_fp == NULL) {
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
    cleanup_logging();

    log_fp = stdout;
    use_stdout = true;
    return true;
}

/**
 * Cleans up logging resources.
 */
void
cleanup_logging()
{
    /* Close the log file if it's not stdout */
    if (log_fp != NULL && !use_stdout) {
        fclose(log_fp);
    }
    log_fp = NULL;
    use_stdout = false;
}

/**
 * Log an HTTP request w/ the modified apache common format: `%a %t "%r" %>s %b`
 */
void
log_request(const char *client_ip, const char *timestamp, const char *method,
            const char *uri, const char *http_version, int status_code,
            int response_size)
{
    if (client_ip == NULL || timestamp == NULL || method == NULL ||
        uri == NULL || http_version == NULL) {
        return;
    }

    /* We have no logging, ignores message */
    if (log_fp == NULL) {
        return;
    }

    fprintf(log_fp, "%s %s \"%s %s %s\" %d %d\n", client_ip, timestamp, method,
            uri, http_version, status_code, response_size);
    fflush(log_fp);
}
