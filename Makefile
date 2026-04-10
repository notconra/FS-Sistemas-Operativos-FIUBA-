CC = gcc
CFLAGS := -ggdb3 -O2 -Wall -std=c11 -D_FILE_OFFSET_BITS=64
CFLAGS += -Wno-unused-function -Wvla

LDLIBS := $(shell pkg-config fuse --cflags --libs)

FS_NAME := fisopfs

SRC := fisopfs.c fs.c
OBJ := $(SRC:.c=.o)

all: $(FS_NAME)


$(FS_NAME): $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) $(LDLIBS) -o $(FS_NAME)

format: .clang-files .clang-format
	xargs -r clang-format -i <$<

build:
	./dock build

run:
	./dock run

exec:
	./dock exec

clean:
	rm -rf $(OBJ) *.o core vgcore.* $(FS_NAME)

testing:
	@echo "Ejecutando testing..."
	@chmod +x test_fisopfs.sh
	@./test_fisopfs.sh

.PHONY: all build clean format docker-build docker-run docker-exec

