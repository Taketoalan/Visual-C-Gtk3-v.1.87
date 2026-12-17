CC = gcc
CXX = g++
CFLAGS = -Wall -Wextra -g $(shell pkg-config --cflags gtk+-3.0)
CXXFLAGS = -Wall -Wextra -g $(shell pkg-config --cflags gtk+-3.0)
LIBS = $(shell pkg-config --libs gtk+-3.0) -lsqlite3

TARGET = visual_c_gtk3
OBJS = main.o designer.o db_designer.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET) $(LIBS)

main.o: main.c ide.h
	$(CC) $(CFLAGS) -c main.c -o main.o

designer.o: designer.c ide.h
	$(CC) $(CFLAGS) -c designer.c -o designer.o

db_designer.o: db_designer.c ide.h
	$(CC) $(CFLAGS) -c db_designer.c -o db_designer.o

clean:
	rm -f $(OBJS) $(TARGET) /tmp/vc_build_temp.c /tmp/vc_build_temp.cpp /tmp/vc_build_app

.PHONY: all clean