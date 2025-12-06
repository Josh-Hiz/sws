#include "directory.h"
#include "../request-resolving.h"

#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <string.h>

HTTPResponse *
directory_handler(HttpRequest *request, char *resolved_path)
{
    int add_slash;
    char *index; /* HTML for dir index. */
    struct dirent *entry;
    DIR *directory;
    size_t directory_capacity;
    size_t html_size;
    ssize_t required;
    size_t temp_cap;
    char *new_html;

    html_size = 0;
    directory_capacity = 4096; /* Start with 4kb to hold directory entry strings */
    
    directory = opendir(resolved_path);
    if(directory == NULL) {
        return generate_response(404, "Not Found", NULL, 0);
    }

    if((index = (char *)malloc(directory_capacity)) == NULL) {
        closedir(directory);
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
            "<ul>\n", request->uri, request->uri);
    
    if(required < 0) {
        free(index);
        closedir(directory);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    /* 
     * The size of the actual html string + what we need to add next + null
     * terminator, if its greater than cap it needs to realloc 
    */
    if(html_size + required + 1 > directory_capacity) {
        temp_cap = directory_capacity * 2;
        if(temp_cap < html_size + required + 1) temp_cap = html_size + required + 1;
        new_html = (char *)realloc(index, temp_cap);
        if(new_html == NULL) {
            free(index);
            closedir(directory);
            return generate_response(500, "Internal Server Error", NULL, 0);
        }
        index = new_html;
        directory_capacity = temp_cap;
    }
    
    /* 
     * Since char * is basically an array that points to the first element, we
     * use pointer arithmetic to calculate where to write the next set of bytes
     * for HTML. Similar to reading files.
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
            "<ul>\n", request->uri, request->uri);
    
    if(required < 0) {
        free(index);
        closedir(directory);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    html_size += required;
    
    while((entry = readdir(directory)) != NULL) {
        if(strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..")){
            continue;
        }
        add_slash = entry->d_type == DT_DIR;
        required = snprintf(NULL, 0, "<li>%s%s</li>\n", entry->d_name, add_slash ? "/" : "");
        if(required < 0) {
            free(index);
            closedir(directory);
            return generate_response(500, "Internal Server Error", NULL, 0);
        }
    
        if(html_size + required + 1 > directory_capacity) {
            temp_cap = directory_capacity * 2;
            if(temp_cap < html_size + required + 1) temp_cap = html_size + required + 1;
            new_html = (char *)realloc(index, temp_cap);
            if(new_html == NULL) {
                free(index);
                closedir(directory);
                return generate_response(500, "Internal Server Error", NULL, 0);
            }
            index = new_html;
            directory_capacity = temp_cap;
        }
        required = snprintf(index + html_size, directory_capacity - html_size, "<li>%s%s</li>\n", entry->d_name, add_slash ? "/" : "");
        if(required < 0) {
            free(index);
            closedir(directory);
            return generate_response(500, "Internal Server Error", NULL, 0);
        }
        html_size += required;
    }

    /* Add remaining html required. */
    required = snprintf(NULL, 0, "</ul>\n</body>\n</html>\n");
    if(required < 0) {
        free(index);
        closedir(directory);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    if(html_size + required + 1 > directory_capacity) {
        temp_cap = directory_capacity * 2;
        if(temp_cap < html_size + required + 1) temp_cap = html_size + required + 1;
        new_html = (char *)realloc(index, temp_cap);
        if(new_html == NULL) {
            free(index);
            closedir(directory);
            return generate_response(500, "Internal Server Error", NULL, 0);
        }
        index = new_html;
        directory_capacity = temp_cap;
    }
    required = snprintf(index + html_size, directory_capacity - html_size, "</ul>\n</body>\n</html>\n");
    if(required < 0) {
        free(index);
        closedir(directory);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }

    html_size += required;
    
    index[html_size] = '\0';

    closedir(directory);

    return generate_response(200, "OK", index, html_size);
}
