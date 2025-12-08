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
#include <time.h>
#include <unistd.h>

/* Linux doesn't have getprogname/setprogname, so we provide our own
 * Some ideas taken from:
 * - https://stackoverflow.com/questions/4605842/how-to-identify-platform-compiler-from-preprocessor-macros
 * - https://github.com/guillemj/libbsd/blob/22fddb16f8430d64b82a1ea08602be5e61ac203b/src/progname.c
 */
#ifdef __linux__
static const char *sws_progname = NULL;

static const char *getprogname(void) {
    return sws_progname;
}

static void setprogname(const char *progname) {
    const char *slash = strrchr(progname, '/');
    if (slash) {
        sws_progname = slash + 1;
    } else {
        sws_progname = progname;
    }
}
#endif

#include "logging.h"
#include "request-parsing.h"
#include "requests/request-resolving.h"

#define BACKLOG 10

/* 4096 bytes is a common standard to use when handling HTTP request
 * parsing, it's also a standard for most filesystem I/O */
#define READSIZE 4096

/* sws version */
#define VERSION "1.0"

/*
 * Creates the server socket for clients to connect to, its settings depend on
 * the CLI arguments given to sws-state.
 */
int
create_socket(int *isv6)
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

    if (g_state.i != NULL) {
        if (inet_pton(AF_INET, g_state.i, &v4addr) == 1) {
            ip_address_set = 4;
        } else if (inet_pton(AF_INET6, g_state.i, &v6addr) == 1) {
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
         (g_state.i != NULL) ? inet_addr(g_state.i) : INADDR_ANY;
        v4sin->sin_port = htons(g_state.p);

        s = v4sin;
        s_size = sizeof(*v4sin);
    } else {
        v6sin = (struct sockaddr_in6 *)&server;
        memset(v6sin, 0, sizeof(*v6sin));

        v6sin->sin6_family = AF_INET6;

        if (g_state.i != NULL) {
            if (inet_pton(AF_INET6, g_state.i, &v6addr) <= 0) {
                fprintf(stderr, "inet_pton failed: %s\n", strerror(errno));
                return -1;
            }
            v6sin->sin6_addr = v6addr;
        } else {
            v6sin->sin6_addr = in6addr_any;
        }

        v6sin->sin6_port = htons(g_state.p);
        s = v6sin;
        s_size = sizeof(*v6sin);

        if (g_state.i == NULL) {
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
reap(int sig)
{
    (void)sig; /* unused */
    /* Lecture 07-signals slides suggest that signals might get merged. So we
     * reap in a loop. See
     * https://stackoverflow.com/questions/8398298/handling-multiple-sigchld
     */
    while (waitpid(-1, NULL, WNOHANG) > 0)
        ;
}

/* Reads the request from the client. */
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
        if (err_chck == NULL) {
            fprintf(stderr, "reading incoming data failed %s\n",
                    strerror(errno));
            free(req_buffer);
            return NULL;
        }
        req_buffer = err_chck;
        req_buffer = strcat(req_buffer, buf);
    }
    return req_buffer;
}

static void
ip(struct sockaddr *client, char *buffer)
{
    struct sockaddr_in *v4client;
    struct sockaddr_in6 *v6client;

    switch (client->sa_family) {
    case AF_INET:
        v4client = (struct sockaddr_in *)client;
        inet_ntop(AF_INET, &(v4client->sin_addr), buffer, INET_ADDRSTRLEN);
        break;
    case AF_INET6:
        v6client = (struct sockaddr_in6 *)client;
        inet_ntop(AF_INET6, &(v6client->sin6_addr), buffer, INET6_ADDRSTRLEN);
        break;
    default:
        /* Should never happen, previous checks will already verify IP address
         * validity */
        break;
    }
}

void
handle_connection(int fd, struct sockaddr_in *v4client,
                  struct sockaddr_in6 *v6client)
{
    HttpRequest *request;
    char *data;
    time_t rn;
    struct tm *gmt;
    /* RFC1945: Example -> Tue, 15 Nov 1994 08:12:31 GMT */
    /* 3 + 1 + 1 + 2 + 1 + 3 + 1 + 4 + 1 + 8 + 1 + 3 = 29 plus 21 extra bytes
     * for safety */
    char datebuffer[50];
    char request_recieved_time[40]; /* 20 bytes required + 20 for safety */
    HTTPResponse *bad_request;
    char response_header[256];
    int header_length;
    HTTPHeader header;
    char clientv6addr[INET6_ADDRSTRLEN];
    char clientv4addr[INET_ADDRSTRLEN];
    
    /* 
     * First read the request from the user and determine whether it is an 
     * invalid request not. 
    */
    data = read_request(fd);
    if (strstr(data, "\r\n\r\n") == NULL) {
        bad_request = generate_response(400, "Bad Request", NULL, 0);
        time(&rn);
        gmt = gmtime(&rn);
        strftime(datebuffer, sizeof(datebuffer), "%a, %d %b %Y %H:%M:%S GMT",
                 gmt);

        header_length =
         snprintf(response_header, sizeof(response_header),
                  "HTTP/1.0 %d %s\r\n"
                  "Date: %s\r\n"
                  "Server: %s/%s\r\n"
                  "Content-Length: %d\r\n"
                  "\r\n",
                  bad_request->status_code, bad_request->reason_text,
                  datebuffer, getprogname(), VERSION, bad_request->body_length);
        // Send header
        send(fd, response_header, header_length, 0);
        if (data != NULL) {
            free(data);
        }
        close(fd);
        return;
    }

    /* Get time request was recieved for logging */
    time(&rn);
    gmt = gmtime(&rn);
    strftime(request_recieved_time, sizeof(request_recieved_time),
             "%Y-%m-%dT%H:%M:%SZ", gmt);

    /* 
     * Now parse the actual request to extract the data we need and determine 
     * if request is bad. If so we cannot have a content-type or length in 
     * the header. 
    */
    request = parse_request(data);
    if (request == NULL) {
        bad_request = generate_response(400, "Bad Request", NULL, 0);
        time(&rn);
        gmt = gmtime(&rn);
        strftime(datebuffer, sizeof(datebuffer), "%a, %d %b %Y %H:%M:%S GMT",
                 gmt);

        header_length =
         snprintf(response_header, sizeof(response_header),
                  "HTTP/1.0 %d %s\r\n"
                  "Date: %s\r\n"
                  "Server: %s/%s\r\n"
                  "Content-Length: %d\r\n"
                  "\r\n",
                  bad_request->status_code, bad_request->reason_text,
                  datebuffer, getprogname(), VERSION, bad_request->body_length);
        // Send header
        send(fd, response_header, header_length, 0);
        free(data);
        close(fd);
        return;
    }

    if (strcmp(request->http_version, "HTTP/1.0") != 0 &&
        strcmp(request->http_version, "HTTP/1.1") != 0) {
        bad_request = generate_response(400, "Bad Request", NULL, 0);
        time(&rn);
        gmt = gmtime(&rn);
        strftime(datebuffer, sizeof(datebuffer), "%a, %d %b %Y %H:%M:%S GMT",
                 gmt);

        header_length =
         snprintf(response_header, sizeof(response_header),
                  "HTTP/1.0 %d %s\r\n"
                  "Date: %s\r\n"
                  "Server: %s/%s\r\n"
                  "Content-Length: %d\r\n"
                  "\r\n",
                  bad_request->status_code, bad_request->reason_text,
                  datebuffer, getprogname(), VERSION, bad_request->body_length);
        // Send header
        send(fd, response_header, header_length, 0);
        free(data);
        close(fd);
        return;
    }

    /*
     * If the request is good, sws will now process it and attempt to return
     * the contet requested.
    */

    /* sets client IP in the request for CGI REMOTE_ADDR env var */
    if (v4client != NULL) {
        ip((struct sockaddr *)v4client, clientv4addr);
        request->client_ip = strdup(clientv4addr);
    } else {
        ip((struct sockaddr *)v6client, clientv6addr);
        request->client_ip = strdup(clientv6addr);
    }

    header.last_modified = NULL;
    header.content_type = NULL;
    HTTPResponse *response = resolve_request(request, &header);

    /* Send response back to client */
    if (response != NULL) {
        /* Construct HTTP response string */

        /* Get current timestamp in GMT */
        time(&rn);
        gmt = gmtime(&rn);
        strftime(datebuffer, sizeof(datebuffer), "%a, %d %b %Y %H:%M:%S GMT",
                 gmt);
        
        /* Build main header. */
        header_length =
         snprintf(response_header, sizeof(response_header),
                  "HTTP/1.0 %d %s\r\n"
                  "Date: %s\r\n"
                  "Server: %s/%s\r\n"
                  "Last-Modified: %s\r\n"
                  "Content-Type: %s\r\n"
                  "Content-Length: %d\r\n"
                  "\r\n",
                  response->status_code, response->reason_text, datebuffer,
                  getprogname(), VERSION,
                  header.last_modified == NULL ? "" : header.last_modified,
                  header.content_type == NULL ? "application/octet-stream"
                                              : header.content_type,
                  response->body_length);

        /* Send header */
        send(fd, response_header, header_length, 0);

        /* Log the request. */

        /* Get client IP. */
        if (v4client != NULL) {
            ip((struct sockaddr *)v4client, clientv4addr);
        } else {
            ip((struct sockaddr *)v6client, clientv6addr);
        }

        log_request(v4client != NULL ? clientv4addr : clientv6addr,
                    request_recieved_time, get_method(&request->method),
                    request->uri, request->http_version, response->status_code,
                    response->body_length);

        /* Send body if it exists AND if request type is GET */
        if (response->body != NULL && response->body_length > 0 &&
            request->method == GET) {
            send(fd, response->body, response->body_length, 0);
        }

        /* Free response body if allocated */
        if (response->body != NULL) {
            free(response->body);
        }
        free(response);
    }
    
    /* Free any other remaining malloc'd data. */
    if (header.last_modified) {
        free(header.last_modified);
    }
    if (header.content_type) {
        free(header.content_type);
    }
    free_request(request);
    free(data);
    close(fd);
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
            fprintf(stderr, "accept failed (V4 Client): %s\n", strerror(errno));
            return;
        }
    }

    if (!debug) {
        if ((pid = fork()) < 0) {
            fprintf(stderr, "fork has failed: %s\n", strerror(errno));
        } else if (!pid) {
            /* Child will begin reading and parsing and what not in
             * handleConnection */
            if (anyOrV6) {
                handle_connection(fd, NULL, &v6client);
            } else {
                handle_connection(fd, &v4client, NULL);
            }
            exit(EXIT_SUCCESS);
        }
        close(fd);
    } else {
        /* call handleConnection but no forking */
        if (anyOrV6) {
            handle_connection(fd, NULL, &v6client);
        } else {
            handle_connection(fd, &v4client, NULL);
        }
    }
}

/*
 * Initialize the server and begin accepting connections.
 */
int
start_server()
{
    int anyOrV6;
    int isv6;
    int sock;

    fd_set ready;
    struct timeval to;

    if ((sock = create_socket(&isv6)) == -1) {
        return EXIT_FAILURE;
    }

    anyOrV6 = (isv6 == 0 || isv6 == 6) ? true : false;

    /* DEBUG */
    if (g_state.d) {
        while (true) {
            handle_socket(sock, anyOrV6, g_state.d);
        }
    } else {
        /* DAEMON */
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
                handle_socket(sock, anyOrV6, g_state.d);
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
    setprogname(argv[0]);

    init_state();

    if (parse_cli_options(argc, argv)) {
        cleanup_state();
        return EXIT_FAILURE;
    }

    if (g_state.h) {
        print_usage();
        cleanup_state();
        return EXIT_SUCCESS;
    }

    /* Resolve absolute paths if not in debug mode */
    if (resolve_absolute_paths()) {
        cleanup_state();
        return EXIT_FAILURE;
    }

    if (validate_state()) {
        cleanup_state();
        return EXIT_FAILURE;
    }

    /* Initialize logging to file or stdout as needed. */
    if (g_state.d) {
        init_logging_stdout();
    } else if (g_state.l != NULL) {
        if (!init_logging_file(g_state.l)) {
            fprintf(stderr, "Failed to initialize logging to '%s': %s\n",
                    g_state.l, strerror(errno));
            cleanup_state();
            return EXIT_FAILURE;
        }
    }

    /* 
     * If debug is not enabled, Daemonize sws, change directory to root "/",
     * and close and redirect fd's to /dev/null 
    */
    if (!g_state.d && daemon(0, 0) == -1) {
        fprintf(stderr, "Error daemonizing sws: %s\n", strerror(errno));
        cleanup_logging();
        cleanup_state();
        return EXIT_FAILURE;
    }

    status = start_server();

    cleanup_logging();
    cleanup_state();

    return status;
}
