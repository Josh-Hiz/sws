#ifndef REQUEST_PARSING_H
#define REQUEST_PARSING_H

/*
 * enum used for httpRequest field Identification
 *
 * fieldtag value :
 * 		0 : method field
 * 		1 : request uri field
 * 		2 : http version field
 * 		3 : if_modified_since date
 *
 */
typedef enum FieldtagId {
    METHOD = 0,
    URI = 1,
    HTTP_VER = 2,
    IF_M_DATE = 3,
} FieldtagId;

/* Enum for the method identification */
typedef enum MethodId {
    GET = 0,
    HEAD = 1,
    UNKNOWN = -1,
} MethodId;

/* Structure used for parsing http requests. */
typedef struct HttpRequest {
    MethodId method;
    char *uri;
    char *http_version;
    char *if_modified_since_date;
    char *client_ip;  /* Remote client IP address */
} HttpRequest;

/*
 * According to the RFC1945 section 5, a valid http request
 * is composed of :
 *
 * Full-Request	= Request-Line
 * 		  *( General-Header
 * 		  | Request-Header
 * 		  | Entity-Header )
 * 		  CRLF
 * 		  [ Entity-Body ]
 *
 * sws only handle HEAD and GET requests and one type of header
 * (If-modified-since), a valid sws request is then :
 *
 * Full-Request	= Request-Line
 * 		  *(Request-Header)
 * 		  CRLF
 *
 * Every other request will be considered invalid.
 *
 *
 * According to the RFC1945 section 5.1, a Request-Line is described as:
 * Request-Line = Method SP Request-URI SP HTTP-Version CRLF
 *
 * every other format will be considered ill-formated leading to
 * an invalid http request error.
 *
 *
 * According to the RFC1945 section 10.9, the If-Modified-Since header
 * is described as :
 *
 * If-Modified-Since = "If-Modified-Since" ":" HTTP-date
 *
 * every other format will be considered ill-formated leading to
 * an invalid http request error.
 */
HttpRequest *parse_request(char *data);
char *get_method(MethodId *ID);
void free_request(HttpRequest *request);
#endif /* !REQUEST_PARSING_H */
