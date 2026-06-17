CC ?= $(CROSS_COMPILE)gcc
CFLAGS ?= -Wall -Wextra -g

TARGET = aesdsocket
SRC = aesdsocket.c

default: all

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET)

.PHONY: all default clean