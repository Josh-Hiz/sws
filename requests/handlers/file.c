#include "file.h"
#include "../request-resolving.h"

#include <sys/stat.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

HTTPResponse *
file_handler(HttpRequest *request, char *resolved_path)
{
    (void)request;
    FILE *file;
    char *buffer;
    struct stat st;
    size_t n;
    size_t total_read;

    file = fopen(resolved_path, "rb");

    /* Should never happen, but just in case. */
    if(file == NULL) {
        return generate_response(404, "Not Found", NULL, 0);
    }

    /* Should never happen, but just in case. */
    if(stat(resolved_path, &st) == -1) {
        fclose(file);
        return generate_response(404, "Not Found", NULL, 0);
    }
    
    /* File is empty. */
    if(st.st_size == 0){
        fclose(file);
        return generate_response(200, "OK", NULL, 0);
    }

    buffer = (char *)malloc(st.st_size + 1);
    /* Special case. */
    if(buffer == NULL) {
        fclose(file);
        return generate_response(500, "Internal Server Error", NULL, 0);
    }
    
    total_read = 0;
    while(total_read < (size_t)st.st_size) {
        /*
         * https://man7.org/linux/man-pages/man3/fread.3.html
         * buffer + total_read will simply move the pointer to the next
         * position that needs to filled in the buffer, i.e since the char *
         * points to the first position in the array, pointer arithmetic allows
         * us to move this pointer to the next position where we need to start 
         * filling the buffer, st.st_size - total_read is just the bytes left 
         * to read in the file 
        */
        if((n = fread(buffer + total_read, 1, (size_t)st.st_size - total_read, file)) == 0) {
            if(ferror(file)) {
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
    
    /* total_read should equal st.st_size at this point */
    buffer[total_read] = '\0';
    
    fclose(file);

    return generate_response(200, "OK", buffer, total_read); 
}
