#ifndef _SWS_H_
#define _SWS_H_

#include <netinet/in.h>

#include <stdbool.h>

#include "config-state.h"


int create_socket(int *isv6);

void reap(int sig);

void handle_connection_v6(int fd, struct sockaddr_in6 client);

void handle_connection_v4(int fd, struct sockaddr_in client);

void handle_socket(int sock, int anyOrV6, bool debug);

int start_server();

#endif /* _SWS_H_ */
