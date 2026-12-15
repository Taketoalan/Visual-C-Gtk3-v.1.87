CC = gcc
CFLAGS = -Wall -Wextra -O2 $(shell pkg-config --cflags gtk+-3.0 sqlite3)
LIBS = $(shell pkg-config --libs gtk+-3.0 sqlite3)

SRCS = main.c designer.c db_manager.c compiler.c
OBJS = $(SRCS:.c=.o)
TARGET = visual-c-gtk3

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET) $(LIBS)

%.o: %.c ide.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)