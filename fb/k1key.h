/* Kindle 1 keyboard: /dev/misc/keyboard, one byte per event.
 * Press = code, release = code + 128, a held key repeats about every 800 ms.
 * All readers share one queue, so pause the stock interface first (run.sh). */
#ifndef K1KEY_H
#define K1KEY_H

/* Codes seen on the device. Letters and digits use the usual Linux codes. */
enum {
    KEY_BKSP = 14, KEY_W = 17, KEY_ENTER = 28, KEY_A = 30, KEY_S = 31,
    KEY_D = 32, KEY_SHIFT = 42, KEY_DOT = 52, KEY_ALT = 56, KEY_SPACE = 57,
    KEY_FONT = 90, KEY_BACK = 91, KEY_WHEEL_CLICK = 92, KEY_NEXT_LEFT = 104,
    KEY_PREV = 109, KEY_NEXT_RIGHT = 124
};

int  key_open(void);        /* 0 on success */
int  key_poll(void);        /* read all waiting events; returns how many */
int  key_active(int code);  /* held now, or tapped since the last key_clear() */
void key_clear(void);       /* forget taps; held keys stay held */
void key_close(void);
#endif
