CFLAGS = -Wall -Werror -Wextra
CC = cc

TARGET = sws
SOURCE = sws.c

all: ${TARGET}

${TARGET}: ${SOURCE}
	${CC} ${CFLAGS} -o ${TARGET} ${SOURCE}

clean:
	rm -f ${TARGET}
