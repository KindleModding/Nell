/* List a folder. uClibc's opendir() needs statx, which the Kindle's kernel lacks. */
#ifndef K1DIR_H
#define K1DIR_H
/* Calls each(name, arg) for every entry except . and .. ; returns -1 if the folder can't be read. */
int dir_list(const char *path, void (*each)(const char *name, void *arg), void *arg);
#endif
