#include "config-state.h"

#include <sys/stat.h>
#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

State g_state;

/* allocated paths that need to be freed */
static char *allocated_dir = NULL;
static char *allocated_cgi = NULL;
static char *allocated_log = NULL;

/*
 * Initialize the global state with default values.
 */
void
init_state(void)
{
    g_state.dir = NULL;
    g_state.c = NULL;
    g_state.i = NULL;
    g_state.l = NULL;
    g_state.h = false;
    g_state.d = false;
    g_state.p = 8080;
}

/*
 * Print usage information.
 */
void
print_usage(void)
{
    printf("Usage: sws [-dh] [-c dir] [-i address] [-l file] [-p port] dir\n");
}

/*
 * Attempts to parse an IP address string and return success if address is
 * valid, failure otherwise.
 */
static int
check_ip_address(const char *address)
{
    struct in_addr v4addr;
    struct in6_addr v6addr;

    if (inet_pton(AF_INET, address, &v4addr) == 1) {
        return EXIT_SUCCESS;
    } else if (inet_pton(AF_INET6, address, &v6addr) == 1) {
        return EXIT_SUCCESS;
    } else {
        fprintf(stderr, "IP address '%s' is invalid IPV4 or IPV6 address\n",
                address);
        return EXIT_FAILURE;
    }
}


/*
 * Checks that a given file path exists and is a directory.
 */
static int
check_directory_exists(const char *dirpath)
{
    struct stat path_stat;

    if (stat(dirpath, &path_stat) == -1) {
        fprintf(stderr, "Cannot run stat on '%s': %s\n", dirpath,
                strerror(errno));
        return EXIT_FAILURE;
    }
    if (!S_ISDIR(path_stat.st_mode)) {
        fprintf(stderr, "Path '%s' is not a directory\n", dirpath);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

/*
 * Parse CLI-options given to sws, will fail if any arguments given are invalid
 * and success otherwise. Will ensure that all arguments given are parsed and
 * valid.
 */
bool
parse_cli_options(int argc, char *argv[])
{
    int ch;
    long port_number;
    char *ep;

    while ((ch = getopt(argc, argv, "dhc:i:l:p:")) != -1) {
        switch (ch) {
        case 'd':
            g_state.d = true;
            break;
        case 'h':
            g_state.h = true;
            return EXIT_SUCCESS;
        case 'c':
            if (check_directory_exists(optarg) != EXIT_SUCCESS) {
                return EXIT_FAILURE;
            }
            g_state.c = optarg;
            break;
        case 'i':
            if (check_ip_address(optarg) == EXIT_FAILURE) {
                return EXIT_FAILURE;
            }
            g_state.i = optarg;
            break;
        case 'l':
            /* The file name can be anything with or without extension. The
             * logging should check if the file exists or not. */
            g_state.l = optarg;
            break;
        case 'p':
            /* By getopt() an argument will be given to port_number otherwise failure */

            /* Parse to valid unsigned short. */
            port_number = strtol(optarg, &ep, 10);

            /* https://man7.org/linux/man-pages/man3/strtol.3.html */

            /* "If nptr is not '\0' but endptr is '\0' on return, the string is valid" */
            if (*ep != '\0') {
                fprintf(stderr, "Parsing port number failed\n");
                return EXIT_FAILURE;
            }

            /*
             * "If underflow occurs, strtol returns LONG_MIN, if overflow occurs
             * strtol returns LONG_MAX, in both cases errno is set to ERANGE"
             */
            if (errno == ERANGE && (
                    port_number == LONG_MAX || port_number == LONG_MIN)) {
                fprintf(stderr, "Invalid port number provided: %s\n",
                        strerror(errno));
                return EXIT_FAILURE;
            }

            /* Port numbers range from 0 to 65535, same as unsigned short */
            if (port_number < 0 || port_number > 65535) {
                fprintf(
                        stderr,
                        "Invalid port number range, must be between 0-65535\n");
                return EXIT_FAILURE;
            }

            g_state.p = (unsigned short)port_number;
            break;
        default:
            printf("Usage: sws [-dh] [-c dir] [-i address] [-l file] [-p port] "
                    "dir\n");
            return EXIT_FAILURE;
        }
    }
    
    if(optind == argc - 1) {
        g_state.dir = argv[optind];
    } else {
        print_usage();
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

/*
 * Validate the state configuration.
 */
bool
validate_state(void)
{
    /* Help mode doesn't require validation */
    if (g_state.h) {
        return EXIT_SUCCESS;
    }

    /* Ensure the directory to serve exists */
    if (g_state.dir == NULL) {
        fprintf(stderr, "Error: No directory specified\n");
        return EXIT_FAILURE;
    }

    if (check_directory_exists(g_state.dir) != EXIT_SUCCESS) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

/*
 * Resolve relative paths to absolute paths for daemon mode.
 */
bool
resolve_absolute_paths(void)
{
    char *abs_path;

    /* Only resolve paths if not in debug mode */
    if (g_state.d) {
        return EXIT_SUCCESS;
    }

    /* Get absolute path to the serve directory */
    abs_path = realpath(g_state.dir, NULL);
    if (abs_path == NULL) {
        fprintf(stderr, "Error finding absolute path for dir '%s': %s\n",
                g_state.dir, strerror(errno));
        return EXIT_FAILURE;
    }
    allocated_dir = abs_path;
    g_state.dir = allocated_dir;

    /* Get absolute path to the CGI directory if given */
    if (g_state.c != NULL) {
        abs_path = realpath(g_state.c, NULL);
        if (abs_path == NULL) {
            fprintf(stderr,
                    "Error finding absolute path for cgi '%s': %s\n",
                    g_state.c, strerror(errno));
            return EXIT_FAILURE;
        }
        allocated_cgi = abs_path;
        g_state.c = allocated_cgi;
    }

    /* Get absolute path to the log file if given */
    if (g_state.l != NULL) {
        abs_path = realpath(g_state.l, NULL);
        if (abs_path == NULL) {
            fprintf(stderr,
                    "Error finding absolute path for log '%s': %s\n",
                    g_state.l, strerror(errno));
            return EXIT_FAILURE;
        }
        allocated_log = abs_path;
        g_state.l = allocated_log;
    }

    return EXIT_SUCCESS;
}

/*
 * Clean up any allocated state resources.
 */
void
cleanup_state(void)
{
    if (allocated_dir != NULL) {
        free(allocated_dir);
        allocated_dir = NULL;
    }
    if (allocated_cgi != NULL) {
        free(allocated_cgi);
        allocated_cgi = NULL;
    }
    if (allocated_log != NULL) {
        free(allocated_log);
        allocated_log = NULL;
    }
}
