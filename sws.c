#include "sws.h"

#include <sys/stat.h>

#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "logging.h"

int
check_ip_address(const char *address)
{
	char addressbuf[INET6_ADDRSTRLEN];

	if (inet_pton(AF_INET, address, addressbuf) == 1) {
		return EXIT_SUCCESS;
	} else if (inet_pton(AF_INET6, address, addressbuf) == 1) {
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

/* TODO: rough network logic. */
int
daemonize_server(State *state)
{
	(void)state;
	return EXIT_SUCCESS;
}

int
debug_server(State *state)
{
	(void)state;
	return EXIT_SUCCESS;
}

int
main(int argc, char *argv[])
{
	State state;

	setprogname(argv[0]);

	state.dir = NULL;
	state.c = NULL;
	state.i = NULL;
	state.l = NULL;
	state.h = false;
	state.d = false;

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

	/* If not in debug mode, enter daemon loop */
	if (!state.d) {

	} else {
		/* Execute non-daemon loop (only accept one connection at a time) */
	}

	cleanup_logging();
	return EXIT_SUCCESS;
}
