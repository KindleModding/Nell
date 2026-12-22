/* Kindle 1 keyboard: /dev/misc/keyboard, one byte per event.
 * Press = code, release = code + 128, a held key repeats about every 800 ms.
 * All readers share one queue, so pause the stock interface first (run.sh). */
#ifndef K1KEY_H
#define K1KEY_H

/* Letters and digits use the usual Linux codes. The full list comes from the stock interface's
 * own table (libmicrowindowsawt.so); not every key has been tried on the device. */
enum {
    KEY_BKSP = 14, KEY_W = 17, KEY_ENTER = 28, KEY_A = 30, KEY_S = 31,
    KEY_D = 32, KEY_SHIFT = 42, KEY_DOT = 52, KEY_SLASH = 53, KEY_ALT = 56, KEY_SPACE = 57,
    KEY_FONT = 90, KEY_BACK = 91, KEY_WHEEL_CLICK = 92, KEY_AT = 94, KEY_SYM = 95,
    KEY_HOME = 98, KEY_NEXT_LEFT = 104, KEY_PREV = 109, KEY_WHEEL_UP = 122,
    KEY_WHEEL_DOWN = 123, KEY_NEXT_RIGHT = 124, KEY_SEARCH = 127
};

int  key_open(void);        /* 0 on success */
int  key_poll(void);        /* read all waiting events; returns how many */
int  key_active(int code);  /* held now, or tapped since the last key_clear() */
void key_clear(void);       /* forget taps; held keys stay held */
void key_close(void);

/* For programs that want one key at a time instead (don't mix with key_poll). */
int  key_wait(int ms);      /* next event (code, or code + 128 for a release), -1 after ms; ms < 0: no limit */
int  key_char(int code);    /* unshifted character printed on the key, 0 if none */
#endif
