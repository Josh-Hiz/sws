CFLAGS = -Wall -Werror -Wextra -O0
DEBUG_FLAGS = ${CFLAGS} -g -fsanitize=leak
CC = gcc

SOURCES = sws.c logging.c config-state.c request-parsing.c requests/handlers/cgi.c requests/handlers/directory.c requests/handlers/file.c requests/request-resolving.c
TARGET = sws
OBJ = ${SOURCES:.c=.o}

all: ${TARGET}

${TARGET}: ${OBJ}
	${CC} ${CFLAGS} ${OBJ} -o ${TARGET}

debug:
	make 'CFLAGS=${DEBUG_FLAGS}' 'TARGET=debug-sws'

%.o: %.c
	${CC} ${CFLAGS} -c $< -o $@

clean:
	rm -f ${OBJ} ${TARGET} debug-sws
