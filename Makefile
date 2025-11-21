CFLAGS = -Wall -Werror -Wextra
CC = cc

SOURCES = sws.c logging.c
TARGET = sws
OBJ = ${SOURCES:.c=.o}

all: ${TARGET}

${TARGET}: ${OBJ}
	${CC} ${CFLAGS} ${OBJ} -o ${TARGET}

%.o: %.c
	${CC} ${CFLAGS} -c $< -o $@

clean:
	rm -f ${OBJ} ${TARGET}
