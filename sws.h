#ifndef _SWS_H_
#define _SWS_H_

#include <netinet/in.h>

#include <stdbool.h>

/* Struct to hold state of sws. */
typedef struct State {
    const char *dir;  /* Hold the directory to serve content */
    const char *c;    /* Hold the CGI directory. */
    const char *i;    /* Hold the IPV4 or IPV6 address to bind to. */
    const char *l;    /* Hold the path to the logging file. */
    unsigned short p; /* Port numbers only range from 0 to 65535. */
    bool d;           /* Bool flag to hold debug mode. */
    bool h;           /* Bool flag for help mode. */
} State;

int check_ip_address(const char *address);

int check_directory_exists(const char *dirpath);

int parse_options(State *state, int argc, char *argv[]);

int create_socket(State *state, int *isv6);

void reap();

void handle_connection_v6(int fd, struct sockaddr_in6 client);

void handle_connection_v4(int fd, struct sockaddr_in client);

void handle_socket(int sock, int anyOrV6, bool debug);

int start_server(State *state);

#endif /* _SWS_H_ */
