#ifndef SWS_CONFIG_STATE_H
#define SWS_CONFIG_STATE_H


#include <stdbool.h>

typedef struct State {
    const char *dir;  /* Hold the directory to serve content */
    const char *c;    /* Hold the CGI directory. */
    const char *i;    /* Hold the IPV4 or IPV6 address to bind to. */
    const char *l;    /* Hold the path to the logging file. */
    unsigned short p; /* Port numbers only range from 0 to 65535. */
    bool d;           /* Bool flag to hold debug mode. */
    bool h;           /* Bool flag for help mode. */
} State;

/* Global state instance */
extern State g_state;


void init_state(void);

/**
 * Parse cli args and set the global state.
 */
bool parse_cli_options(int argc, char *argv[]);

/**
 * Validate the state configuration (check directories exist, etc).
 */
bool validate_state(void);

/**
 * Resolve relative paths to absolute paths for daemon mode.
 * This needs to be called before daemonizing or we may lose cwd.
 */
bool resolve_absolute_paths(void);


void print_usage(void);


void cleanup_state(void);

#endif // SWS_CONFIG_STATE_H
