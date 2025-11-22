#include "sws.h"

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <netinet/in.h>

#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "logging.h"

#define BACKLOG 10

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
			/* Parse to valid unsigned short. */
			port_number = strtol(optarg, &ep, 10);
			if (port_number < 0 || *ep != '\0' ||
			    (errno == ERANGE &&
			     (port_number == LONG_MAX || port_number == LONG_MIN))) {
				fprintf(stderr, "Illegal port number '%s' provided\n", optarg);
				return EXIT_FAILURE;
			}
			/* port_number must be within bounds to avoid value loss during
			 * casting. */
			if (port_number > USHRT_MAX) {
				fprintf(
					stderr,
					"Port number '%s' out of bounds, must be between 0-65535\n",
					optarg);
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

int
start_server(State *state)
{
    int fd;
    int anyOrV6;
    int isv6;
    int rval;
    int sock;
    socklen_t length;
	struct sockaddr_in v4client;
	struct sockaddr_in6 v6client;
    
    char buf[BUFSIZ];

    if ((sock = create_socket(state, &isv6)) == -1) {
		return EXIT_FAILURE;
	}

	anyOrV6 = (isv6 == 0 || isv6 == 6) ? true : false;
    
    /* DEBUG */
    if(state->d) {
        for(;;) {
            if(anyOrV6) {
                memset(&v6client, 0, sizeof(v6client));
                length = sizeof(v6client);
                if((fd = accept(sock, (struct sockaddr *)&v6client, &length)) < 0) {
                    fprintf(stderr, "accept error in debug (V6): %s\n", strerror(errno));
                    continue;
                }
            } else {
                memset(&v4client, 0, sizeof(v4client));
                length = sizeof(v4client);
                if((fd = accept(sock, (struct sockaddr *)&v4client, &length)) < 0) {
                    fprintf(stderr, "accept error in debug (V4): %s\n", strerror(errno));
                    continue;
                }
            }
            do {
                bzero(buf, sizeof(buf));
                if((rval = read(fd, buf, BUFSIZ)) < 0) {
                    fprintf(stderr, "Error reading stream: %s\n", strerror(errno));
                }
                if(rval == 0) {
                    /* Ending connection */
                    printf("Ending connection...");
                } else {
                    /* Process the request */
                    printf("Client sent: %s\n", buf);
                }
            } while(rval != 0);
            (void)close(fd);
        }
    } else {
        /* Select fork loop */
    }

	return EXIT_SUCCESS;
}

int
main(int argc, char *argv[])
{
	int status;
	State state;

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

	/* If debug is not enabled, daemonize, and set logging as needed, otherwise,
	 * set logging to stdout */
	if (!state.d) {
		/* Daemonize sws, change directory to root "/", and close and redirect
		 * fd's to /dev/null */
		if (daemon(0, 0) == -1) {
			fprintf(stderr, "Error daemonizing sws: %s\n", strerror(errno));
			return EXIT_FAILURE;
		}
		if (state.l != NULL) {
			init_logging_file((char *)state.l);
		}
	} else {
		init_logging_stdout();
	}

	status = start_server(&state);

	cleanup_logging();
	return status;
}
