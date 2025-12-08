/* Required for strptime and timegm on Linux
 * See man pages for strptime(3) and feature_test_macros(7)
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif


#include "file.h"

#include <sys/stat.h>

#include <magic.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../request-resolving.h"

HTTPResponse *
file_handler(HttpRequest *request, char *resolved_path, HTTPHeader *header)
{
    FILE *file;
    char *buffer;
    struct stat st;
    size_t n;
    size_t total_read;
    struct tm *gmt;
    char *datebuffer;
    magic_t mag;
    const char *content_type;
    struct tm ifmodified;
    time_t rn;
    time_t modgmt;

    /* Should never happen, but just in case. */
    if (stat(resolved_path, &st) == -1) {
        return generate_response(404, "Not Found", NULL, 0);
    }

    if (request->if_modified_since_date != NULL) {
        memset(&ifmodified, 0, sizeof(ifmodified));
        if (strptime(request->if_modified_since_date,
                     "%a, %d %b %Y %H:%M:%S GMT", &ifmodified) != NULL) {
            rn = time(NULL);
            modgmt = timegm(&ifmodified);
            if (modgmt <= rn && st.st_mtime <= modgmt) {
                gmt = gmtime(&st.st_mtime);
                datebuffer = (char *)malloc(50);
                if (datebuffer == NULL) {
                    return generate_response(500, "Internal Server Error", NULL,
                                             0);
                }
                strftime(datebuffer, 50, "%a, %d %b %Y %H:%M:%S GMT", gmt);
                header->last_modified = datebuffer;
                header->content_type = strdup("application/octet-stream");
                return generate_response(304, "Not Modified", NULL, 0);
            }
        }
    }

    file = fopen(resolved_path, "rb");

    /* Should never happen, but just in case. */
    if (file == NULL) {
        return generate_response(404, "Not Found", NULL, 0);
    }

    /* File is empty. */
    if (st.st_size == 0) {
        fclose(file);
        gmt = gmtime(&st.st_mtime);
        datebuffer = (char *)malloc(50);
        if (datebuffer == NULL) {
            return generate_response(500, "Internal Server Error", NULL, 0);
        }
        strftime(datebuffer, 50, "%a, %d %b %Y %H:%M:%S GMT", gmt);
        header->last_modified = datebuffer;
        header->content_type = strdup("application/octet-stream");
        return generate_response(200, "OK", NULL, 0);
    }

    buffer = (char *)malloc(st.st_size + 1);
    /* Special case. */
    if (buffer == NULL) {
        fclose(file);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    total_read = 0;
    while (total_read < (size_t)st.st_size) {
        /*
         * https://man7.org/linux/man-pages/man3/fread.3.html
         * buffer + total_read will simply move the pointer to the next
         * position that needs to filled in the buffer, i.e since the char *
         * points to the first position in the array, pointer arithmetic allows
         * us to move this pointer to the next position where we need to start
         * filling the buffer, st.st_size - total_read is just the bytes left
         * to read in the file
         */
        if ((n = fread(buffer + total_read, 1, (size_t)st.st_size - total_read,
                       file)) == 0) {
            if (ferror(file)) {
                free(buffer);
                fclose(file);
                return generate_response(500, "Internal Server Error", NULL, 0);
            }
            /*
             * Based on manual pages, this only happens if EOF is hit early,
             * this should not happen, but in case just break and return
             * whatever was put in the buffer.
             */
            break;
        }
        total_read += n;
    }

    buffer[total_read] = '\0';

    fclose(file);

    /* Get the last modified time and place it in header struct. */

    /* RFC1945: Example -> Tue, 15 Nov 1994 08:12:31 GMT */
    /* 3 + 1 + 1 + 2 + 1 + 3 + 1 + 4 + 1 + 8 + 1 + 3 = 29 plus 21 extra bytes
     * for safety */
    datebuffer = (char *)malloc(50);
    if (datebuffer == NULL) {
        free(buffer);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }
    gmt = gmtime(&st.st_mtime);
    strftime(datebuffer, 50, "%a, %d %b %Y %H:%M:%S GMT", gmt);
    header->last_modified = datebuffer;

    /* Get content type using magic */
    mag = magic_open(MAGIC_NONE);

    if (mag == NULL) {
        free(buffer);
        /*
         * By RFC1945 section 7.2.1, if content-type cannot be determined, then
         * by default we use application/octet-stream
         */
        return generate_response(200, "OK", buffer, total_read);
    }

    if (magic_load(mag, NULL) != 0) {
        free(buffer);
        magic_close(mag);
        /*
         * By RFC1945 section 7.2.1, if content-type cannot be determined, then
         * by default we use application/octet-stream
         */
        return generate_response(200, "OK", buffer, total_read);
    }

    content_type = magic_file(mag, resolved_path);

    if (content_type == NULL) {
        free(buffer);
        magic_close(mag);
        /*
         * By RFC1945 section 7.2.1, if content-type cannot be determined, then
         * by default we use application/octet-stream
         */
        return generate_response(200, "OK", buffer, total_read);
    }

    header->content_type = strdup(content_type);
    magic_close(mag);

    return generate_response(200, "OK", buffer, total_read);
}
