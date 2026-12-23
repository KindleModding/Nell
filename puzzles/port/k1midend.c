/* The unchanged midend.c, plus functions that need to look inside it. */
#include "midend.c"
#include <unistd.h>
#include "k1midend.h"

void k1_finish(midend *me)
{
    bool timing = me->timing;
    int i;

    me->timing = false;                         /* or the clock would jump, too */
    for (i = 0; i < 10 && (me->anim_time > 0 || me->flash_time > 0); i++) midend_timer(me, 100.0F);
    me->timing = timing;
}

void k1_clock(midend *me, float seconds) { if (me->timing) me->elapsed += seconds; }
void k1_no_shortcuts(midend *me) { me->one_key_shortcuts = false; }
int k1_moves(midend *me) { return me->statepos; }
const game_state *k1_state(midend *me) { return me->states[me->statepos - 1].state; }
const game_drawstate *k1_drawstate(midend *me) { return me->drawstate; }

void k1_reseed(midend *me)
{
    void *seed;
    int n;
    get_random_seed(&seed, &n);
    random_free(me->random);
    me->random = random_new(seed, n);
    sfree(seed);
}

static int put(int fd, const char *s)
{
    int n = s ? strlen(s) + 1 : 0, k;
    char head[12];

    sprintf(head, "%10d\n", n);
    if (write(fd, head, 11) != 11) return -1;
    for (; n > 0; n -= k, s += k) if ((k = write(fd, s, n)) <= 0) return -1;
    return 0;
}

int k1_generate(midend *me, int fd)
{
    me->newgame_can_store_undo = false;
    me->genmode = GOT_NOTHING;
    midend_new_game(me);
    return put(fd, me->desc) || put(fd, me->aux_info) || put(fd, me->seedstr) ? 1 : 0;
}

const char *k1_install(midend *me, char *data, int len)
{
    char *part[3];
    struct midend_serialise_buf old = { NULL, 0, 0 };
    int i, n, at = 0;

    for (i = 0; i < 3; i++) {
        if (at + 11 > len) return "incomplete";
        n = atoi(data + at);
        at += 11;
        if (n < 0 || n > len - at || (n && data[at + n - 1])) return "incomplete";
        part[i] = n ? data + at : NULL;
        at += n;
    }
    if (!part[0] || me->ourgame->validate_desc(me->params, part[0])) return "not valid";
    if (me->newgame_can_store_undo) {           /* so that "Undo" can bring back the old puzzle */
        midend_purge_states(me);
        midend_serialise(me, midend_serialise_buf_write, &old);
    }
    if (me->curparams) me->ourgame->free_params(me->curparams);
    me->curparams = me->ourgame->dup_params(me->params);
    sfree(me->desc); sfree(me->privdesc); sfree(me->aux_info); sfree(me->seedstr);
    me->desc = dupstr(part[0]);
    me->privdesc = NULL;
    me->aux_info = part[1] ? dupstr(part[1]) : NULL;
    me->seedstr = part[2] ? dupstr(part[2]) : NULL;
    me->genmode = GOT_DESC;
    me->newgame_can_store_undo = false;
    midend_new_game(me);
    sfree(me->newgame_undo.buf);
    me->newgame_undo = old;
    return NULL;
}
