/* Required for strptime and timegm on Linux
 * See man pages for strptime(3) and feature_test_macros(7)
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "directory.h"

#include <sys/stat.h>

#include <errno.h>
#include <fts.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../request-resolving.h"
#include "file.h"

static int
alphabetical_comparator(const FTSENT **a, const FTSENT **b)
{
    return strcmp((*a)->fts_name, (*b)->fts_name);
}

HTTPResponse *
directory_handler(HttpRequest *request, char *resolved_path, HTTPHeader *header)
{
    FTS *fts;
    FTSENT *ftchildren;
    FTSENT *ftentry;
    FTSENT *ftdir;
    char *path[2];

    int add_slash;
    char *index; /* HTML for dir index. */
    size_t directory_capacity;
    size_t html_size;
    ssize_t required;
    size_t temp_cap;
    char *new_html;
    HTTPResponse *file_handler_response;
    struct stat st;
    struct tm *gmt;
    char *datebuffer;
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

    path[0] = resolved_path;
    path[1] = NULL;

    /* Utilize fts in order to run through the directory in alphabetical order.
     */
    fts = fts_open(path, FTS_PHYSICAL | FTS_NOCHDIR, alphabetical_comparator);

    if (fts == NULL) {
        return generate_response(404, "Not Found", NULL, 0);
    }

    /* Check if fts entry itself is considered a directory. */
    ftdir = fts_read(fts);
    if (ftdir == NULL || ftdir->fts_info != FTS_D) {
        fts_close(fts);
        return generate_response(404, "Not Found", NULL, 0);
    }

    /* Get the children in the directory. */
    errno = 0;
    ftchildren = fts_children(fts, 0);
    if (ftchildren == NULL) {
        if (errno != 0) {
            fts_close(fts);
            return generate_response(500, "Internal Server Error", NULL, 0);
        }
    }

    /* Run one full pass to detect index.html */
    ftentry = ftchildren;
    while (ftentry != NULL) {
        if (ftentry->fts_name[0] == '.') {
            ftentry = ftentry->fts_link;
            continue;
        }

        if (strcmp(ftentry->fts_name, "index.html") == 0) {
            if (ftentry->fts_info == FTS_F) {
                char* full_path = (char *)malloc(strlen(ftentry->fts_path) + strlen(ftentry->fts_name) + 1);
                strcpy(full_path, ftentry->fts_path);
                strcat(full_path, ftentry->fts_name);

                file_handler_response =
                 file_handler(request, full_path, header);
                fts_close(fts);
                free(full_path);
                return file_handler_response;
            }
        }
        ftentry = ftentry->fts_link;
    }

    directory_capacity =
     4096; /* Start with 4kb to hold directory entry strings */

    if ((index = (char *)malloc(directory_capacity)) == NULL) {
        fts_close(fts);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    /* Add initial metadata */
    /* https://linux.die.net/man/3/snprintf */
    /*
     * snprintf will return the number of bytes it would have written if output
     * was truncated if enough space had been available. So supplying NULL and 0
     * will give the string length
     */
    required = snprintf(NULL, 0,
                        "<!DOCTYPE html>\n"
                        "<html>\n"
                        "<head>\n"
                        "  <meta charset=\"utf-8\">\n"
                        "  <title>Index for %s</title>\n"
                        "</head>\n"
                        "<body>\n"
                        "<h1>Index for %s</h1>\n"
                        "<ul>\n",
                        request->uri, request->uri);

    if (required < 0) {
        free(index);
        fts_close(fts);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    html_size = 0;

    /*
     * The size of the actual html string + what we need to add next + null
     * terminator, if its greater than cap it needs to realloc so we can add
     * more content to HTML.
     */
    if (html_size + required + 1 > directory_capacity) {
        temp_cap = directory_capacity * 2;
        if (temp_cap < html_size + required + 1) {
            temp_cap = html_size + required + 1;
        }
        new_html = (char *)realloc(index, temp_cap);
        if (new_html == NULL) {
            free(index);
            fts_close(fts);
            return generate_response(500, "Internal Server Error", NULL, 0);
        }
        index = new_html;
        directory_capacity = temp_cap;
    }

    /*
     * Since char * is basically an array that points to the first element, we
     * use pointer arithmetic to calculate where to write the next set of bytes
     * for HTML. Similar to reading files. index + html_size moves the pointer
     * to the next position in the array to begin writing html,
     * directory_capacity - the current html_size is the amount of bytes that
     * need to be written to the html without going over capacity,
     */
    required = snprintf(index + html_size, directory_capacity - html_size,
                        "<!DOCTYPE html>\n"
                        "<html>\n"
                        "<head>\n"
                        "  <meta charset=\"utf-8\">\n"
                        "  <title>Index for %s</title>\n"
                        "</head>\n"
                        "<body>\n"
                        "<h1>Index for %s</h1>\n"
                        "<ul>\n",
                        request->uri, request->uri);

    if (required < 0) {
        free(index);
        fts_close(fts);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    html_size += required;

    ftentry = ftchildren;
    while (ftentry != NULL) {
        if (ftentry->fts_name[0] == '.') {
            ftentry = ftentry->fts_link;
            continue;
        }
        /*
         * For each file, if its a directory add a slash to the end of it, for
         * regular files, just replicate the logic previously for adding the
         * initial metadata for the html.
         */
        add_slash = ftentry->fts_info == FTS_D;
        required = snprintf(NULL, 0, "<li>%s%s</li>\n", ftentry->fts_name,
                            add_slash ? "/" : "");
        if (required < 0) {
            free(index);
            fts_close(fts);
            return generate_response(500, "Internal Server Error", NULL, 0);
        }

        if (html_size + required + 1 > directory_capacity) {
            temp_cap = directory_capacity * 2;
            if (temp_cap < html_size + required + 1) {
                temp_cap = html_size + required + 1;
            }
            new_html = (char *)realloc(index, temp_cap);
            if (new_html == NULL) {
                free(index);
                fts_close(fts);
                return generate_response(500, "Internal Server Error", NULL, 0);
            }
            index = new_html;
            directory_capacity = temp_cap;
        }
        required =
         snprintf(index + html_size, directory_capacity - html_size,
                  "<li>%s%s</li>\n", ftentry->fts_name, add_slash ? "/" : "");
        if (required < 0) {
            free(index);
            fts_close(fts);
            return generate_response(500, "Internal Server Error", NULL, 0);
        }
        html_size += required;
        ftentry = ftentry->fts_link;
    }

    /* Add remaining html required, just repeating the same thing as before. */
    required = snprintf(NULL, 0, "</ul>\n</body>\n</html>\n");
    if (required < 0) {
        free(index);
        fts_close(fts);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    if (html_size + required + 1 > directory_capacity) {
        temp_cap = directory_capacity * 2;
        if (temp_cap < html_size + required + 1) {
            temp_cap = html_size + required + 1;
        }
        new_html = (char *)realloc(index, temp_cap);
        if (new_html == NULL) {
            free(index);
            fts_close(fts);
            return generate_response(500, "Internal Server Error", NULL, 0);
        }
        index = new_html;
        directory_capacity = temp_cap;
    }
    required = snprintf(index + html_size, directory_capacity - html_size,
                        "</ul>\n</body>\n</html>\n");
    if (required < 0) {
        free(index);
        fts_close(fts);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    html_size += required;

    index[html_size] = '\0';

    fts_close(fts);

    /* RFC1945: Example -> Tue, 15 Nov 1994 08:12:31 GMT */
    /* 3 + 1 + 1 + 2 + 1 + 3 + 1 + 4 + 1 + 8 + 1 + 3 = 29 plus 21 extra bytes
     * for safety */
    datebuffer = (char *)malloc(50);
    if(datebuffer == NULL) {
        free(index);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    gmt = gmtime(&ftdir->fts_statp->st_mtime);
    strftime(datebuffer, 50, "%a, %d %b %Y %H:%M:%S GMT", gmt);
    header->last_modified = datebuffer;

    header->content_type = strdup("text/html");

    return generate_response(200, "OK", index, html_size);
}
