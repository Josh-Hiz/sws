#include "cgi.h"

#include <sys/stat.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <magic.h>

#include "../../config-state.h"
#include "../request-resolving.h"

#define CGI_BUFFER_SIZE 4096 /* 4KB buffer for CGI output, kinda arbitrary */

/**
 * Build the environment array for the CGI script.
 * These are defined in RFC3875 section 4.1
 * TODO: MAKE SURE WE HAVE ALL THE REQUIRED ONES!
 */
static char **
build_cgi_env(HttpRequest *request, char *script_path)
{
    char **env;
    int i = 0;

    (void)script_path; /* unused for now */

    /* Allocate space for environment variables */
    env = (char **)malloc(sizeof(char *) * 16);
    if (!env) {
        return NULL;
    }

    /* According to RFC3875, the environment contains meta-variables about the request which MUST be set. */

    /* 4.1.1 AUTH_TYPE, 4.1.2 CONTENT_LENGTH, 4.1.3 CONTENT_TYPE - skipped since they don't apply */

    /* 4.1.4 GATEWAY_INTERFACE */
    env[i] = strdup("GATEWAY_INTERFACE=CGI/1.1");
    if (!env[i])
        goto fail;
    i++;

    /* NOTE: i think it turns out that we don't NEED to actually have these at all */

    // /* 4.1.5 PATH_INFO - empty for simple case */
    // env[i] = strdup("PATH_INFO=");
    // if (!env[i])
    //     goto fail;
    // i++;

    // /* 4.1.6 PATH_TRANSLATED */
    // {
    //     char *pt = malloc(strlen("PATH_TRANSLATED=") + strlen(script_path) + 1);
    //     if (!pt)
    //         goto fail;
    //     sprintf(pt, "PATH_TRANSLATED=%s", script_path);
    //     env[i] = pt;
    //     i++;
    // }

    /* 4.1.7 QUERY_STRING */
    {
        char *query = NULL;
        if (request->uri) {
            query = strchr(request->uri, '?');
        }
        if (query) {
            char *qs = malloc(strlen("QUERY_STRING=") + strlen(query + 1) + 1);
            if (!qs)
                goto fail;
            sprintf(qs, "QUERY_STRING=%s", query + 1);
            env[i] = qs;
        } else {
            env[i] = strdup("QUERY_STRING=");
        }
        if (!env[i])
            goto fail;
        i++;
    }

    /* 4.1.8 REMOTE_ADDR */
    if (request->client_ip) {
        char *remote_addr = malloc(strlen("REMOTE_ADDR=") + strlen(request->client_ip) + 1);
        if (!remote_addr) {
            goto fail;
        }
        sprintf(remote_addr, "REMOTE_ADDR=%s", request->client_ip);
        env[i] = remote_addr;
        i++;
    }


    /* 4.1.12 REQUEST_METHOD */
    if (request->method == GET) {
        env[i] = strdup("REQUEST_METHOD=GET");
    } else if (request->method == HEAD) {
        env[i] = strdup("REQUEST_METHOD=HEAD");
    } else {
        env[i] = strdup("REQUEST_METHOD=UNKNOWN");
    }
    if (!env[i])
        goto fail;
    i++;

    /* 4.1.13 SCRIPT_NAME */
    if (request->uri) {
        char *script_name = malloc(
                strlen("SCRIPT_NAME=") + strlen(request->uri) + 1);
        if (!script_name)
            goto fail;
        sprintf(script_name, "SCRIPT_NAME=%s", request->uri);
        env[i] = script_name;
        i++;
    }

    /* 4.1.16 SERVER_PROTOCOL */
    env[i] = strdup("SERVER_PROTOCOL=HTTP/1.0");
    if (!env[i])
        goto fail;
    i++;

    /* 4.1.17 SERVER_SOFTWARE */
    env[i] = strdup("SERVER_SOFTWARE=sws/1.0");
    if (!env[i])
        goto fail;
    i++;


    env[i] = NULL;
    return env;

fail:
    /* we go backwards freeing anything allocated */
    while (i > 0) {
        i--;
        free(env[i]);
    }
    free(env);
    return NULL;
}


static void
free_cgi_env(char **env)
{
    int i;

    if (!env) {
        return;
    }

    for (i = 0; env[i] != NULL; i++) {
        free(env[i]);
    }
    free(env);
}

HTTPResponse *
cgi_handler(HttpRequest *request, char *resolved_path, HTTPHeader *header)
{
    int pipefd[2];
    pid_t pid;
    char **cgi_env;
    char *output;
    size_t output_size, output_capacity;
    ssize_t n;
    char buffer[CGI_BUFFER_SIZE];
    int status;
    struct stat st;

    /* check if CGI directory was specified */
    if (!g_state.c) {
        return generate_response(403, "Forbidden", NULL, 0);
    }

    /* check we have a path and tat the file exists */
    if (!resolved_path || stat(resolved_path, &st) == -1) {
        return generate_response(404, "Not Found", NULL, 0);
    }

    /* make sure its regular file and executable  */
    if (!S_ISREG(st.st_mode) || access(resolved_path, X_OK) == -1) {
        return generate_response(403, "Forbidden", NULL, 0);
    }

    /* pipe for capturing output */
    if (pipe(pipefd) == -1) {
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    /* prep env for cgi call */
    cgi_env = build_cgi_env(request, resolved_path);
    if (!cgi_env) {
        close(pipefd[0]);
        close(pipefd[1]);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    pid = fork();
    if (pid == -1) {
        free_cgi_env(cgi_env);
        close(pipefd[0]);
        close(pipefd[1]);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    /* child, executes the cgi script */
    if (pid == 0) {

        /* close read end */
        close(pipefd[0]);

        /* redirect stdout to pipe */
        if (dup2(pipefd[1], STDOUT_FILENO) == -1) {
            _exit(1); /* kill child on error */
        }
        close(pipefd[1]);

        execle(resolved_path, resolved_path, (char *)NULL, cgi_env);

        _exit(1); /* exec failed, kill child */
    }

    /* BELOW IS Parent, reads the cgi output */

    /* close write end */
    close(pipefd[1]);

    /* Read output from CGI */
    output_capacity = CGI_BUFFER_SIZE;
    output_size = 0;
    output = (char *)malloc(output_capacity);
    if (!output) {
        close(pipefd[0]);
        free_cgi_env(cgi_env);
        waitpid(pid, &status, 0);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    while ((n = read(pipefd[0], buffer, CGI_BUFFER_SIZE)) > 0) {
        /* cursed doublign buffer size when we need to */
        if (output_size + n >= output_capacity) {
            output_capacity *= 2;
            char *new_output = (char *)realloc(output, output_capacity);
            if (!new_output) {
                free(output);
                close(pipefd[0]);
                free_cgi_env(cgi_env);
                waitpid(pid, &status, 0);
                return generate_response(500, "Internal Server Error", NULL, 0);
            }
            output = new_output;
        }
        memcpy(output + output_size, buffer, n);
        output_size += n;
    }

    close(pipefd[0]);

    waitpid(pid, &status, 0);
    free_cgi_env(cgi_env);

    /* if child crashed or somehting return 500 */
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        free(output);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    /* null terminate output, in case cgi output is text */
    if (output_size + 1 > output_capacity) {
        char *new_output = (char *)realloc(output, output_size + 1);
        if (!new_output) {
            free(output);
            return generate_response(500, "Internal Server Error", NULL, 0);
        }
        output = new_output;
    }
    output[output_size] = '\0';


    magic_t mag = magic_open(MAGIC_NONE);

    if (mag == NULL) {
        /* We couldn't determine the content type, so its octet stream by default */
        return generate_response(200, "OK", output, (int)output_size);
    }
    if (magic_load(mag, NULL) != 0) {
        magic_close(mag);
        /* We couldn't determine the content type, so its octet stream by default */
        return generate_response(200, "OK", output, (int)output_size);
    }

    const char *content_type = magic_buffer(mag, output, output_size);

    header->content_type = strdup(content_type);
    magic_close(mag);


    return generate_response(200, "OK", output, (int)output_size);
}
