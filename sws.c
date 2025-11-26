#include "sws.h"

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <netinet/in.h>

#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "logging.h"
#include "request-parsing.h"

#define BACKLOG 10

/* 4096 bytes is a common standard to use when handling HTTP request
 * parsing, it's also a standard for most filesystem I/O */
#define READSIZE 4096

/*
 * Attempts to parse an IP address string and return success if address is
 * valid, failure otherwise.
 */
int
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
int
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
int
parse_options(State *state, int argc, char *argv[])
{
    int ch;
    long port_number;
    char *ep;

    while ((ch = getopt(argc, argv, "dhc:i:l:p:")) != -1) {
        switch (ch) {
        case 'd':
            state->d = true;
            break;
        case 'h':
            state->h = true;
            return EXIT_SUCCESS;
        case 'c':
            if (check_directory_exists(optarg) != EXIT_SUCCESS) {
                return EXIT_FAILURE;
            }
            state->c = optarg;
            break;
        case 'i':
            if (check_ip_address(optarg) == EXIT_FAILURE) {
                return EXIT_FAILURE;
            }
            state->i = optarg;
            break;
        case 'l':
            /* The file name can be anything with or without extension. The
             * logging should check if the file exists or not. */
            state->l = optarg;
            break;
        case 'p':
            /* By getopt() an argument will be given to port_number otherwise failure */

            /* Parse to valid unsigned short. */
            port_number = strtol(optarg, &ep, 10);
            
            /* https://man7.org/linux/man-pages/man3/strtol.3.html */
            
            /* "If nptr is not '\0' but endptr is '\0' on return, the string is valid" */
            if(*ep != '\0') {
                fprintf(stderr, "Parsing port number failed\n");
                return EXIT_FAILURE;
            }
            
            /* 
             * "If underflow occurs, strtol returns LONG_MIN, if overflow occurs
             * strtol returns LONG_MAX, in both cases errno is set to ERANGE"
             */
            if(errno == ERANGE && (port_number == LONG_MAX || port_number == LONG_MIN)) {
                fprintf(stderr, "Invalid port number provided: %s\n", strerror(errno));
                return EXIT_FAILURE;
            }

            /* Port numbers range from 0 to 65535, same as unsigned short */
            if(port_number < 0 || port_number > 65535) {
                fprintf(stderr, "Invalid port number range, must be between 0-65535\n");
                return EXIT_FAILURE;
            }

            state->p = (unsigned short)port_number;
            break;
        default:
            printf("Usage: sws [-dh] [-c dir] [-i address] [-l file] [-p port] "
                   "dir\n");
            return EXIT_FAILURE;
        }
    }

    return EXIT_SUCCESS;
}

/*
 * Creates the server socket for clients to connect to, its settings depend on
 * the CLI arguments given to sws-state.
 */
int
create_socket(State *state, int *isv6)
{
    int domain;
    int sock;
    short ip_address_set;
    struct sockaddr_storage server;
    struct sockaddr_in *v4sin;
    struct sockaddr_in6 *v6sin;
    void *s;
    int v6only;
    struct in_addr v4addr;
    struct in6_addr v6addr;
    socklen_t s_size;

    ip_address_set = 6;

    if (state->i != NULL) {
        if (inet_pton(AF_INET, state->i, &v4addr) == 1) {
            ip_address_set = 4;
        } else if (inet_pton(AF_INET6, state->i, &v6addr) == 1) {
            ip_address_set = 6;
        }
    }

    domain = (ip_address_set == 4) ? PF_INET : PF_INET6;
    *isv6 = (domain == PF_INET) ? 4 : 6;

    if ((sock = socket(domain, SOCK_STREAM, 0)) < 0) {
        fprintf(stderr, "Error opening stream socket: %s\n", strerror(errno));
        return -1;
    }

    if (domain == PF_INET) {
        v4sin = (struct sockaddr_in *)&server;
        memset(v4sin, 0, sizeof(*v4sin));

        v4sin->sin_family = AF_INET;
        v4sin->sin_addr.s_addr =
         (state->i != NULL) ? inet_addr(state->i) : INADDR_ANY;
        v4sin->sin_port = htons(state->p);

        s = v4sin;
        s_size = sizeof(*v4sin);
    } else {
        v6sin = (struct sockaddr_in6 *)&server;
        memset(v6sin, 0, sizeof(*v6sin));

        v6sin->sin6_family = AF_INET6;

        if (state->i != NULL) {
            if (inet_pton(AF_INET6, state->i, &v6addr) <= 0) {
                fprintf(stderr, "inet_pton failed: %s\n", strerror(errno));
                return -1;
            }
            v6sin->sin6_addr = v6addr;
        } else {
            v6sin->sin6_addr = in6addr_any;
        }

        v6sin->sin6_port = htons(state->p);
        s = v6sin;
        s_size = sizeof(*v6sin);

        if (state->i == NULL) {
            v6only = 0;
            *isv6 = 0;
            if (setsockopt(sock, IPPROTO_IPV6, IPV6_V6ONLY, (void *)&v6only,
                           sizeof(v6only)) < 0) {
                fprintf(stderr, "setsockopt failed: %s\n", strerror(errno));
                return -1;
            }
        }
    }

    if (bind(sock, (struct sockaddr *)s, s_size) != 0) {
        fprintf(stderr, "Bind failed: %s\n", strerror(errno));
        return -1;
    }

    if (listen(sock, BACKLOG) < 0) {
        fprintf(stderr, "listen has failed: %s\n", strerror(errno));
        return -1;
    }

    return sock;
}

/* Signal handler for SIGCHLD, you may or may not really need this. */
void
reap()
{
    /* Lecture 07-signals slides suggest that signals might get merged. So we
     * reap in a loop. See
     * https://stackoverflow.com/questions/8398298/handling-multiple-sigchld
     */
    while (waitpid(-1, NULL, WNOHANG) > 0)
        ;
}

// TODO: read the whole request and pass the created data
//  to parse_request
char *
read_request(int fd)
{
    char *req_buffer;
    char *err_chck;
    char buf[READSIZE];
    int bytes_read = 1, req_size;

    memset(&buf, 0, READSIZE);

    /* Init the request_buffer */
    req_buffer = calloc(1, sizeof(char));
    req_size = 1;

    if (req_buffer == NULL) {
        fprintf(stderr, "reading incoming data failed: %s\n", strerror(errno));
        return NULL;
    }

    /* While we did not find the end of a request, read */
    while (strstr(req_buffer, "\r\n\r\n") == NULL) {
        /* Read the client fd and handle possible error */
        bytes_read = read(fd, buf, READSIZE);
        if (bytes_read == -1) {
            fprintf(stderr, "reading incoming data failed: %s\n",
                    strerror(errno));
            free(req_buffer);
            return NULL;
        }

        /*if the fd is empty stop here */
        if (bytes_read == 0) {
            break;
        }

        req_size += bytes_read;

        /*
         * if no error while reading has been found, realloc
         * the request_buffer by the number of read chars and
         * concat the chars to the requests.
         */
        err_chck = realloc(req_buffer, req_size);
        if (err_chck == NULL && req_buffer != NULL) {
            fprintf(stderr, "reading incoming data failed %s\n",
                    strerror(errno));
            free(req_buffer);
            return NULL;
        }
        free(req_buffer);
        req_buffer = err_chck;
        req_buffer = strcat(req_buffer, buf);
    }
    return req_buffer;
}

void
handle_connection_v6(int fd, struct sockaddr_in6 client)
{
    /* Use this for ipv6 or ANY */
    (void)client;

    HttpRequest *request;
    char *data = read_request(fd);
    request = parse_request(data);

    // TODO : DO WHATEVER WE WANT WITH THE REQUEST PAST HERE

    if (request == NULL) {
        // TODO : THROW BAD REQUEST (400)
        fprintf(stderr, "ill-formated request\n");
    }

    free_request(request);
    free(data);

    return;
}

void
handle_connection_v4(int fd, struct sockaddr_in client)
{
    (void)client;

    HttpRequest *request;
    char *data = read_request(fd);
    request = parse_request(data);

    // TODO : DO WHATEVER WE WANT WITH THE REQUEST PAST HERE

    if (request == NULL) {
        // TODO : THROW BAD REQUEST (400)
        fprintf(stderr, "ill-formated request\n");
    }

    free_request(request);
    free(data);

    return;
}

/*
 * Main function to accept() connections to, in debug mode no forking will
 * occur and will be synchronous.
 */
void
handle_socket(int sock, int anyOrV6, bool debug)
{
    int fd;
    pid_t pid;
    struct sockaddr_in6 v6client;
    struct sockaddr_in v4client;
    socklen_t length;

    if (anyOrV6) {
        memset(&v6client, 0, sizeof(v6client));
    } else {
        memset(&v4client, 0, sizeof(v4client));
    }

    length = anyOrV6 ? sizeof(v6client) : sizeof(v4client);

    if (anyOrV6) {
        if ((fd = accept(sock, (struct sockaddr *)&v6client, &length)) < 0) {
            fprintf(stderr, "accept failed (V6 Client): %s\n", strerror(errno));
            return;
        }
    } else {
        if ((fd = accept(sock, (struct sockaddr *)&v4client, &length)) < 0) {
            fprintf(stderr, "accept failed (V6 Client): %s\n", strerror(errno));
            return;
        }
    }

    /* TODO: How do you want to handle errors here */
    if (!debug) {
        if ((pid = fork()) < 0) {
            fprintf(stderr, "fork has failed: %s\n", strerror(errno));
        } else if (!pid) {
            /* Child will begin reading and parsing and what not in
             * handleConnection */
            if (anyOrV6) {
                handle_connection_v6(fd, v6client);
            } else {
                handle_connection_v4(fd, v4client);
            }
            exit(EXIT_SUCCESS);
        }
    } else {
        /* call handleConnection but no forking */
        if (anyOrV6) {
            handle_connection_v6(fd, v6client);
        } else {
            handle_connection_v4(fd, v4client);
        }
    }
}

/*
 * Initialize the server and begin accepting connections.
 */
int
start_server(State *state)
{
    int anyOrV6;
    int isv6;
    int sock;

    fd_set ready;
    struct timeval to;

    if ((sock = create_socket(state, &isv6)) == -1) {
        return EXIT_FAILURE;
    }

    anyOrV6 = (isv6 == 0 || isv6 == 6) ? true : false;

    /* DEBUG */
    if (state->d) {
        while (true) {
            handle_socket(sock, anyOrV6, state->d);
        }
    } else {
        /* DAEMON */
        /* Might need to change some of this if required */
        if (signal(SIGCHLD, reap) == SIG_ERR) {
            fprintf(stderr, "signal failed: %s\n", strerror(errno));
            return EXIT_FAILURE;
        }
        while (true) {
            FD_ZERO(&ready);
            FD_SET(sock, &ready);
            to.tv_sec = 5; /* Sleep */
            to.tv_usec = 0;
            if (select(sock + 1, &ready, 0, 0, &to) < 0) {
                if (errno != EINTR) {
                    fprintf(stderr, "select has failed: %s\n", strerror(errno));
                }
                continue;
            }
            if (FD_ISSET(sock, &ready)) {
                handle_socket(sock, anyOrV6, state->d);
            } else {
                printf("Idly sitting waiting for connections");
            }
        }
    }
    return EXIT_SUCCESS;
}

/*
 * sws is a simple web server that speaks a limited version of http1, it will
 * take requests from a client and serve a specific given directory, it also
 * supports CGI and directory settings.
 */
int
main(int argc, char *argv[])
{
    int status;
    State state;
    char *abs_path;

    setprogname(argv[0]);

    state.dir = NULL;
    state.c = NULL;
    state.i = NULL;
    state.l = NULL;
    state.h = false;
    state.d = false;
    state.p = 8080;

    /* Parse options to ensure that all arguments are given. */
    if (parse_options(&state, argc, argv) != EXIT_SUCCESS) {
        return EXIT_FAILURE;
    }

    if (state.h) {
        printf(
         "Usage: sws [-dh] [-c dir] [-i address] [-l file] [-p port] dir\n");
        return EXIT_SUCCESS;
    }

    if (optind == argc - 1) {
        state.dir = argv[optind];
    } else {
        /* If required dir string is not provided then error. */
        printf(
         "Usage: sws [-dh] [-c dir] [-i address] [-l file] [-p port] dir\n");
        return EXIT_FAILURE;
    }

    /* Ensure the directory we want to serve from also exists. */
    if (check_directory_exists(state.dir) != EXIT_SUCCESS) {
        return EXIT_FAILURE;
    }

    /* If not in debug mode, we gotta grab absolute paths for dir, cgi dir,
     * and log file. */
    if (!state.d) {
        /* Get absolute path to the serve directory */
        abs_path = realpath(state.dir, NULL);
        if (abs_path == NULL) {
            fprintf(stderr, "Error finding absolute path for dir '%s': %s\n",
                    state.dir, strerror(errno));
            return EXIT_FAILURE;
        }
        state.dir = abs_path;

        /* Get absolute path to the cgi directory if given */
        if (state.c != NULL) {
            abs_path = realpath(state.c, NULL);
            if (abs_path == NULL) {
                fprintf(stderr,
                        "Error finding absolute path for cgi '%s': %s\n",
                        state.c, strerror(errno));
                return EXIT_FAILURE;
            }
            state.c = abs_path;
        }

        /* Get absolute path to the log file if given */
        if (state.l != NULL) {
            abs_path = realpath(state.l, NULL);
            if (abs_path == NULL) {
                fprintf(stderr,
                        "Error finding absolute path for log '%s': %s\n",
                        state.l, strerror(errno));
                return EXIT_FAILURE;
            }
            state.l = abs_path;
        }
    }


    /* Initialize logging to file or stdout as needed. */
    if (state.d) {
        init_logging_stdout();
    } else if (state.l != NULL) {
        if (!init_logging_file(state.l)) {
            fprintf(stderr, "Failed to initialize logging to '%s': %s\n",
                    state.l, strerror(errno));
            return EXIT_FAILURE;
        }
    }

    /* If debug is not enabled, Daemonize sws, change directory to root "/",
     * and close and redirect fd's to /dev/null */
    if (!state.d && daemon(0, 0) == -1) {
        fprintf(stderr, "Error daemonizing sws: %s\n", strerror(errno));
        return EXIT_FAILURE;
    }

    status = start_server(&state);

    cleanup_logging();
    return status;
}
