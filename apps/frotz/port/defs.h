/* Settings that Frotz's own Makefile would generate. */
#ifndef COMMON_DEFINES_H
#define COMMON_DEFINES_H
#define UNIX
#define MAX_UNDO_SLOTS 500
#define MAX_FILE_NAME 80
#define TEXT_BUFFER_SIZE 512
#define INPUT_BUFFER_SIZE 200
#define STACK_SIZE 1024
#define NO_BLORB        /* port/kindle.c finds the game in a Blorb file by itself */
#define NO_SOUND
#define USE_UTF8
#endif
