#include "request-parsing.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
 * set_request_field : this routine set one of the HttpRequest struct
 * argument request by the char pointer argument str depending on
 * fieldtag
 *
 * Note :
 * 	fieldtag value :
 * 		0 : method field
 * 		1 : request uri field
 * 		2 : http version field
 * 		3 : if_modified_since date
 *
 * 	anything other tag will be invalid and will not have any effect,
 * 	request will be unchanged. no string will be allocated if fieldtag
 * 	is invalid
 *
 */
static void
set_request_field(HttpRequest *request, char *str, int fieldtag)
{
    /*
     * If the fieldtag is valid create the string
     * otherwise leave with error.
     */
    if (fieldtag < 3) {
	char * field = strdup(str);
	MethodId methodid = UNKNOWN;
        switch (fieldtag) {
        case 0:
	    if (strcmp(str, "GET") == 0) {
		methodid = GET;
	    } else if (strcmp(str, "HEAD") == 0) {
		methodid = HEAD;
	    }
            request->method = methodid;
            break;
        case 1:
            request->uri = field;
            break;
        case 2:
            request->http_version = field;
            break;
        case 3:
            request->if_modified_since_date = field;
            break;
        default:
            /* Not reached */
            break;
        }
    }
}

/* parse_request_header : this routine parse the string argument line
 * as it was a request header (more info see RFC1945 section 5.1).
 *
 * return EXIT_SUCCESS (0) on success
 * return EXIT_FAILURE (1) on failure (ill formated request header)
 *
 * Note : Every header that is not If-modified-since are ignored
 * and EXIT_SUCCESS is returned
 */
static int
parse_request_header(HttpRequest *request, char *line, int *pos)
{
    char *end = line;
    char saved = 0; 
    char *field = line;
    char *value = NULL;
    char *split = NULL;
    
    /* place end at the end of the header */
    while (strncmp(end, "\r\n", 2) != 0) {
	    end++;
	    if (*end == '\0') {
		    return EXIT_FAILURE;
	    }
    }
    /* 
     * skip the crlf (\r\n) and save the next header
     * starting char 
     */
    end += 2;
    saved = *end;
    *end = '\0';

    /* 
     * place split on the ':' indicating the middle of
     * the header 
     */
    split = strchr(field, ':');
    if (split == NULL) {
        return EXIT_FAILURE;
    }
    *split = '\0';
    
    if (strcmp(field, "If-Modified-Since") == 0) {
	
	/* place value after the splitting char */
	value = (split + 1);
    	/* skip to the value of the header */
    	while (strncmp(value, "\r\n", 2) != 0) {
       		value++;
    	}
    	
	*value = '\0';
	split++;
	/* place the  where we stopped the parsing of the header */
	if (*split != '\0') {
        	request->if_modified_since_date = strdup(split);
    	}
	split--;
	*value = '\r';
    } 
    *split = ':';
    *pos += (end - line);
    *end = saved;

    return EXIT_SUCCESS;
}

/* parse_request_line : this routine parse the string argument line
 * as it was a request line (more info see RFC1945 section 5.1).
 *
 * return EXIT_SUCCESS (0) on success
 * return EXIT_FAILURE (1) on failure (ill formated request line)
 *
 * Note : None
 */
static int
parse_request_line(HttpRequest *request, char *line, int *pos)
{
    int fieldtag = 0;
    char *ptr = line;
    char *token = line;

    while (*ptr != '\0') {
        if (strncmp(ptr, "\r\n", 2) == 0) {
            *ptr = '\0';
            set_request_field(request, token, fieldtag);
            *ptr = '\r';
            *(pos) += 2;
            break;
        }

        if (*ptr == ' ') {
            *ptr = '\0';
            set_request_field(request, token, fieldtag);
            *ptr = ' ';
            fieldtag++;
            token = (ptr + 1);
        }
        *(pos) += 1;
        ptr++;
    }

    /*
     * If we found invalid nb tokens during request line parsing
     * it means the request line was ill formated.
     */
    if (fieldtag <= 1 || fieldtag >= 3) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

/* free_request : this routine free the HttpRequest struct
 * pointed by 'request' pointer.
 *
 * Note : None
 */
void
free_request(HttpRequest *request)
{
    if (request != NULL) {
        if (request->uri) {
            free(request->uri);
        }
        if (request->http_version) {
            free(request->http_version);
        }
        if (request->if_modified_since_date) {
            free(request->if_modified_since_date);
        }
        free(request);
    }
}

void
log_parse_request(HttpRequest *request)
{
    if (request == NULL) {
        return;
    }

    printf("REQUEST AFTER PARSING:\n");
    printf("Method requested : %i\n", request->method);
    printf("Request uri (ptr: %p): '%s'\n", (void *)request->uri, request->uri);
    printf("Http version (ptr: %p): '%s'\n", (void *)request->http_version,
           request->http_version);
    printf("If_modified_since date (ptr: %p): '%s'\n",
           (void *)request->if_modified_since_date,
           request->if_modified_since_date);
    return;
}

/* parse_request : this routine create and return an HttpRequest struct
 * by parsing the request received from the client pointed by 'data' pointer
 *
 * Note : if the parser fail to understand the request it return NULL.
 */
HttpRequest *
parse_request(char *data)
{
    int pos = 0;
    HttpRequest *request = calloc(1, sizeof(HttpRequest));

    if (request == NULL) {
        return NULL;
    }

    /* Parse the request line */
    if (parse_request_line(request, data, &pos)) {
	free_request(request);
        return NULL;
    }
    data += pos;

    /* while there is header to parse, parse them */
    while (*data != 0 && (strcmp(data, "\r\n") != 0)) {
	    pos = 0;
	    if (parse_request_header(request, data, &pos)) {
		    free_request(request);
		    return NULL;
	    }
	    data += pos;
    }


    return request;
}
