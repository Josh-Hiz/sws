#include "request-parsing.h"

#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

void
free_request(HttpRequest * request)
{
	if (request != NULL) {

		if (request->method) {
			free(request->method);
		}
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
set_request_field(HttpRequest * request, char * str, int fieldtag) 
{
	/* 
	 * If the fieldtag is valid create the string
	 * otherwise leave with error.
	 */
	if (fieldtag < 3) {
		switch(fieldtag) {
			case 0:

				request->method = strdup(str);
				break;
			case 1:
				request->uri = strdup(str);
				break;
			case 2:
				request->http_version = strdup(str);
				break;
			case 3:
				request->if_modified_since_date = strdup(str);
				break;
			default:
				/* Not reached */
				break;
		}

	} else {
		free(str);
	}
}

/* parse_request_line : this routine parse the string argument line
 * as it was a request line (more info see RFC1945 section 5.1).
 *
 * return EXIT_SUCCESS (0) on success
 * return EXIT_FAILURE (1) on failure 
 *
 * Note : None
 */ 
static int
parse_request_line(HttpRequest * request, char * line, int * pos) 
{
	int fieldtag = 0;
	char * ptr = line;
	char * token = line;
	
	while (*ptr != '\0') {
		if (strncmp(ptr, "\r\n", 2) == 0) {
			*ptr = '\0';
			set_request_field(request, token, fieldtag);
			*ptr = ' ';
			*(pos) += 2;
			break;
		}

		if (*ptr == ' ') {
			*ptr = '\0';
			set_request_field(request, token, fieldtag);
			*ptr = ' ';
			fieldtag++;
			token = ptr++;
		}
		*(pos) += 1;
		ptr++;
	}

	/* 
	 * If we found invalid nb tokens during request line parsing 
	 * it means the request line was ill formated.
	 */
	if (fieldtag <= 1 || fieldtag >= 3) {
		//TODO: SEND BACK A BAD REQUEST ERROR (400) TO CLIENT
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;

}

//TODO: REMOVE BEFORE PR
void
log_parse_request(HttpRequest * request) 
{
	if (request == NULL)
		return;

	printf("Request after parsing:\n");
	printf("Method requested: %s\n", request->method);
	printf("Request uri: %s\n", request->uri);
	printf("Http version: %s\n", request->http_version);
	printf("If_modified_since date: %s\n", 
			request->if_modified_since_date);
	return;
}

HttpRequest *
parse_request(char * data) 
{
	int pos = 0;
	HttpRequest * request = calloc(1, sizeof(HttpRequest));
	if (request == NULL) {
		fprintf(stderr, "error while parsing request %s", strerror(errno));
		return NULL;
	}

	parse_request_line(request, data, &pos);
	data += pos;

	log_parse_request(request);

	printf(":\n\nunparsed possible header line : %s\n", data);
	return NULL;

}

