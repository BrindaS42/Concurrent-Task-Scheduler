CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -O2 -pthread
INCLUDES = -Isrc

SRCS = src/main.c src/queue.c src/task.c src/worker.c
OBJS = $(SRCS:.c=.o)
TARGET = scheduler

.PHONY: all debug tsan clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $(OBJS)

%.o: %.c
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

debug: CFLAGS = -Wall -Wextra -Wpedantic -g -O0 -pthread
debug: clean $(TARGET)

tsan: CFLAGS = -Wall -Wextra -Wpedantic -g -O2 -fsanitize=thread -pthread
tsan: clean $(TARGET)

clean:
	rm -f $(OBJS) $(TARGET) $(TARGET).exe
