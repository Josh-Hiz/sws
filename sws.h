#ifndef _SWS_H_
#define _SWS_H_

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

void daemonize(State *state);

void print_usage();

int check_ip_address(const char *address);

int check_directory_exists(const char *dirpath);

int parse_options(State *state, int argc, char *argv[]);

#endif /* _SWS_H_ */
