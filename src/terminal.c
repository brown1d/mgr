#ifdef __APPLE__
#include <sys/ioctl.h>
#include <util.h>
#else
#define _DEFAULT_SOURCE
#include <pty.h>
#endif
#include "mgr.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "window.h"

#include <stdio.h>
enum { MAXESC = 20, W_ESCAPE = 1, W_MINUS = 2 };
#define W(field) (p->field)
static int scale(Pane *p, int value, int extent) {
    return p->state.absolute ? value : (int)((int64_t)value * extent / 1000);
}
static int sx(Pane *p, int v) { return scale(p, v, p->cols * 8); }
static int sy(Pane *p, int v) { return scale(p, v, p->rows * 16); }
static Bitmap *map(Pane *p, int id) { return id >= 0 && id <= MAX_MAPS ? p->maps[id] : NULL; }
static void replace_depth(Pane *p, int id, int w, int h, int depth) {
    if (id < 1 || id > MAX_MAPS)
        return;
    free(p->maps[id]);
    p->maps[id] = bitmap_depth(w, h, depth);
}
static void replace_map(Pane *p, int id, int w, int h) {
    replace_depth(p, id, w, h, SCREEN_DEPTH);
}
static int drawing(const Pane *p) {
    return indexed_op(p->state.op, p->state.ink, p->state.paper);
}
// Move both the character index used by cut and the live raster, including graphics.
static void edit(Pane *p, int at, int n, bool rows, bool insert) {
    int stride = rows ? p->cols : 1,
        limit = rows ? p->rows * p->cols : (at / p->cols + 1) * p->cols;
    n = SDL_min(SDL_max(n, 1), (limit - at) / stride);
    int gap = n * stride, rest = limit - at - gap;
    int from = at + (insert ? 0 : gap), to = at + (insert ? gap : 0),
        clear = at + (insert ? 0 : rest);
    memmove(p->cells + to, p->cells + from, rest);
    memset(p->cells + clear, ' ', gap);
    Bitmap *m = p->maps[0];
    bit_blit(m, to % p->cols * 8, to / p->cols * 16, rows ? p->cols * 8 : rest * 8,
             rows ? rest / stride * 16 : 16, 12, m, from % p->cols * 8, from / p->cols * 16);
    bit_blit(m, clear % p->cols * 8, clear / p->cols * 16, rows ? p->cols * 8 : n * 8,
             rows ? n * 16 : 16, indexed_op(0, p->state.fg, p->state.bg), NULL, 0, 0);
}
static void advance(Pane *p) {
    if (p->th && p->row == p->ty + p->th - 1) {
        int w = p->tw, h = p->th, x = p->tx, y = p->ty;
        for (int j = 0; j < h - 1; j++)
            memmove(p->cells + (y + j) * p->cols + x, p->cells + (y + j + 1) * p->cols + x, w);
        memset(p->cells + p->row * p->cols + x, ' ', w);
        bit_blit(p->maps[0], x * 8, y * 16, w * 8, (h - 1) * 16, 12, p->maps[0], x * 8,
                 (y + 1) * 16);
        bit_blit(p->maps[0], x * 8, p->row * 16, w * 8, 16,
                 indexed_op(0, p->state.fg, p->state.bg), NULL, 0, 0);
        return;
    }
    if (++p->row < p->rows)
        return;
    edit(p, 0, 1, true, false);
    p->row = p->rows - 1;
}
static void info(Pane *p, int type) {
    char buf[256] = "\n";
    if (list_windows(p, type)) {
        p->queries++;
        return;
    }
    switch (type) {
    case G_FLAGS:
        snprintf(buf, sizeof buf, "%x %d %d %d %d\n", p->state.modes, p->state.fg, p->state.bg,
                 p->state.ink, p->state.paper);
        break;
    case G_TERMCAP:
        snprintf(
            buf, sizeof(buf),
            "px|mgr|MGR Modern:%sli#%d:co#%d:bs:cl=^L:ce=\\E%c:cd=\\E%c:cm=\\E%%r%%d,%%d%c:"
            "al=\\E%c:dl=\\E%c:ic=\\E%c:dc=\\E%c:up=\\E%c:do=\\E%c:nd=\\E%c:so=\\E%c:se=\\E%c:"
            "\n",
            p->state.nowrap ? "" : "am:", p->rows, p->cols, E_CLEAREOL, E_CLEAREOS, E_CUP,
            E_ADDLINE, E_DELETELINE, E_ADDCHAR, E_DELETECHAR, E_UPLINE, E_DOWN, E_RIGHT,
            E_STANDOUT, E_STANDEND);
        break;
    case G_TEXT:
        snprintf(buf, sizeof(buf), "%d %d %d %d\n", p->tx * 8, p->ty * 16, p->tw * 8,
                 p->th * 16);
        break;
    case G_MOUSE2: {
        int x = p->mouse_x - p->x, y = p->mouse_y - p->y;
        if (!p->state.absolute) {
            x = x * 1000 / (p->cols * 8);
            y = y * 1000 / (p->rows * 16);
        }
        snprintf(buf, sizeof(buf), "%d %d %d\n", x, y, p->buttons);
        break;
    }
    case G_MOUSE:
        snprintf(buf, sizeof(buf), "%d %d %d\n", p->mouse_x, p->mouse_y, p->buttons);
        break;
    case G_COORDS:
        snprintf(buf, sizeof(buf), "%d %d %d %d\n", p->x, p->y, p->cols * 8, p->rows * 16);
        break;
    case G_WINSIZE:
        snprintf(buf, sizeof(buf), "%d %d\n", p->cols, p->rows);
        break;
    case G_STATUS:
        snprintf(buf, sizeof(buf), "%c\n",
                 p->focused   ? C_ACTIVE
                 : p->covered ? C_OBSCURED
                              : C_EXPOSED);
        break;
    case G_FONT: {
        int id = p->state.face;
        snprintf(buf, sizeof(buf), "8 16 %d %s\n", id,
                 p->fonts[id] ? p->fonts[id]->name : "default");
    } break;
    case G_SYSTEM:
        snprintf(buf, sizeof(buf), "localhost %d %d %d %d\n", WIDTH, HEIGHT, BORDER,
                 SCREEN_DEPTH);
        break;
    case G_CURSOR:
        snprintf(buf, sizeof(buf), "%d %d %d %d %d\n", p->col, p->row, p->state.gx, p->state.gy,
                 p->state.cursor);
        break;
    }
    send_text(p, buf);
    p->queries++;
}
static Bitmap *duplicate(const Bitmap *m) {
    if (!m)
        return NULL;
    Bitmap *result = bitmap_depth(m->wide, m->high, m->depth);
    if (result)
        memcpy(result->data, m->data, sizeof(uint32_t) * m->stride * m->high);
    return result;
}
static void discard(State *s) {
    for (int i = 0; i <= MAX_MAPS; i++)
        free(s->images[i]);
    free(s->saved);
    free(s->cells);
}
static void environment(Pane *p, int mask, bool push) {
    State *s = &p->state, t = {.op = 12, .fg = 1, .ink = 1};
    if (push) {
        if (p->depth == 16) {
            p->overflow++;
            return;
        }
        State *slot = &p->stack[p->depth];
        *slot = *s;
        slot->x = p->x;
        slot->y = p->y;
        slot->cols = p->cols;
        slot->rows = p->rows;
        slot->row = p->row;
        slot->col = p->col;
        slot->pen_x = p->pen_x;
        slot->pen_y = p->pen_y;
        slot->positioned = p->positioned;
        slot->hidden = p->hide_cursor;
        slot->tx = p->tx;
        slot->ty = p->ty;
        slot->tw = p->tw;
        slot->th = p->th;
        slot->mx = p->mouse_x;
        slot->my = p->mouse_y;
        if (mask & P_WINDOW) {
            slot->images[0] = duplicate(p->maps[0]);
            slot->cells = malloc(CAPACITY);
            if (slot->cells)
                memcpy(slot->cells, p->cells, CAPACITY);
        }
        if (mask & P_BITMAP)
            for (int i = 1; i <= MAX_MAPS; i++) {
                if (mask & P_CLEAR) {
                    slot->images[i] = p->maps[i];
                    p->maps[i] = NULL;
                } else
                    slot->images[i] = duplicate(p->maps[i]);
            }
        if (mask & (P_MENU | P_EVENT)) {
            Bindings *saved = malloc(sizeof(*saved));
            if (saved)
                *saved = p->bindings;
            p->stack[p->depth].saved = saved;
        }
        p->stack[p->depth++].mask = mask;
        if (!(mask & P_CLEAR))
            return;
    } else {
        if (p->overflow) {
            p->overflow--;
            return;
        }
        if (!p->depth)
            return;
        if (p->depth == p->overlay)
            p->overlay = 0;
        t = p->stack[--p->depth];
        mask = t.mask;
    }
    if (!push && (mask & P_POSITION)) {
        if (p->cols != t.cols || p->rows != t.rows)
            resize_pane(p, t.cols, t.rows);
        p->x = t.x;
        p->y = t.y;
    }
    if (!push && (mask & P_MOUSE)) {
        p->mouse_x = t.mx;
        p->mouse_y = t.my;
        if (p->desktop) {
            p->desktop->x = t.mx;
            p->desktop->y = t.my;
        }
    }
    if (!push && (mask & P_BITMAP))
        for (int i = 1; i <= MAX_MAPS; i++) {
            free(p->maps[i]);
            p->maps[i] = t.images[i];
            t.images[i] = NULL;
        }
    if (t.images[0] && t.cells) {
        int w = SDL_min(p->cols, t.cols), h = SDL_min(p->rows, t.rows);
        bit_blit(p->maps[0], 0, 0, w * 8, h * 16, 12, t.images[0], 0, 0);
        for (int i = 0; i < h; i++)
            memcpy(p->cells + i * p->cols, t.cells + i * t.cols, w);
    }
    if (mask & P_TEXT) {
        p->tx = SDL_min(t.tx, p->cols - 1);
        p->ty = SDL_min(t.ty, p->rows - 1);
        p->tw = SDL_min(t.tw, p->cols - p->tx);
        p->th = SDL_min(t.th, p->rows - p->ty);
    }
    if (mask & P_MENU) {
        if (t.saved) {
            memcpy(p->bindings.menus, t.saved->menus, sizeof(p->bindings.menus));
            memcpy(p->bindings.selected, t.saved->selected, sizeof(p->bindings.selected));
        } else {
            memset(p->bindings.menus, 0, sizeof(p->bindings.menus));
            memset(p->bindings.selected, 0, sizeof(p->bindings.selected));
        }
    }
    if (mask & P_EVENT) {
        if (t.saved)
            memcpy(p->bindings.event, t.saved->event, sizeof(p->bindings.event));
        else
            memset(p->bindings.event, 0, sizeof(p->bindings.event));
    }
    if (mask & P_FONT)
        s->face = t.face;
    discard(&t);
    if (mask & P_FLAGS) {
        s->vi = t.vi;
        s->modes = t.modes;
        s->overstrike = t.overstrike;
        p->hide_cursor = false;
        s->inverse = t.inverse;
        s->dupkey = t.dupkey;
        s->absolute = t.absolute;
        s->reverse = t.reverse;
        s->nowrap = t.nowrap;
    }
    if (mask & P_CURSOR) {
        s->cursor = t.cursor;
        p->hide_cursor = false;
        if (!push) {
            p->row = SDL_min(p->rows - 1, t.row);
            p->col = SDL_min(p->cols - 1, t.col);
            p->positioned = t.positioned;
            p->hide_cursor = t.hidden;
            p->pen_x = t.pen_x;
            p->pen_y = t.pen_y;
        }
        s->gx = t.gx;
        s->gy = t.gy;
    }
    if (mask & P_COLOR) {
        s->fg = t.fg;
        s->bg = t.bg;
    }
    if (mask & P_BITOP) {
        s->op = t.op;
        s->ink = t.ink;
        s->paper = t.paper;
    }
}
// win_subs.c win_rop: one field selects an operation, four/five fill,
// six/eight copy. Two fields change colour only on colour displays.
static void rop(Pane *p, int n, int *a) {
    if (n == 1) {
        p->state.op = a[0] & 15;
        return;
    }
    if (n == 2) {
        if (a[0] >= 0)
            p->state.ink = a[0];
        if (a[1] >= 0)
            p->state.paper = a[1];
        return;
    }
    if (n != 4 && n != 5 && n != 6 && n != 8)
        return;
    int dst = n == 5 ? a[4] : n == 8 ? a[6] : 0, src = n == 8 ? a[7] : 0;
    int x = sx(p, a[0]), y = sy(p, a[1]), w = sx(p, a[2]), h = sy(p, a[3]);
    if (n >= 6 && !map(p, src))
        return;
    if (dst && !map(p, dst))
        replace_map(p, dst, x + w, y + h);
    bit_blit(map(p, dst), x, y, w, h, drawing(p), n >= 6 ? map(p, src) : NULL,
             n >= 6 ? sx(p, a[4]) : 0, n >= 6 ? sy(p, a[5]) : 0);
    if (n >= 6)
        p->copies++;
}
static void vector(Pane *p, Bitmap *m, int x, int y, int u, int v) {
    line(m, sx(p, x), sy(p, y), sx(p, u), sy(p, v), drawing(p));
    p->vectors++;
}
// Consume binary bytes before interpreting ESC, CR or NUL. grunch() uses
// two biased nibbles and an 0x88 marker to lift the pen for one step.

// Downloaded actions can only reach a client while its terminal is noncanonical.
// A client that dies without popping its environment must not type into the shell.
void app_input(Pane *p, const char *text) {
    p = primary(p);
    struct termios mode;
    if (p->fd >= 0 && tcgetattr(p->fd, &mode) == 0 && !(mode.c_lflag & ICANON))
        send_text(p, text);
}
bool notify(Pane *p, int id) {
    if (id < -2 || id > 17)
        return false;
    const char *in = p->bindings.event[id + 2];
    if (!*in)
        return false;
    Desktop *d = p->desktop;
    Pane *under = NULL;
    if (d)
        for (int i = 0; i < d->count; i++)
            if (inside(&d->p[i], p->mouse_x, p->mouse_y)) {
                under = &d->p[i];
                break;
            }
    char result[8192] = {0};
    size_t used = 0;
    for (; *in && used < sizeof(result) - 40; in++) {
        if (*in == '%' && in[1] == 'p') {
            int x = p->mouse_x - p->x - BORDER, y = p->mouse_y - p->y - BORDER;
            if (!p->state.absolute) {
                x = x * 1000 / (p->cols * 8);
                y = y * 1000 / (p->rows * 16);
            }
            used += snprintf(result + used, 40, "%d %d", x, y);
            in++;
        } else {
            if (*in == '%' && in[1]) {
                char tmp[96] = "";
                const char *value = tmp;
                switch (*++in) {
                case '%':
                    value = "%";
                    break;
                case 'P':
                    snprintf(tmp, sizeof tmp, "%d %d", (p->mouse_x - p->x - BORDER) / 8 - p->tx,
                             (p->mouse_y - p->y - BORDER) / 16 - p->ty);
                    break;
                case 'X':
                case 'S': {
                    Pane *q = *in == 'X' ? p : under;
                    if (q)
                        snprintf(tmp, sizeof tmp, "%d %d %d %d", q->x, q->y, pw(q), ph(q));
                    break;
                }
                case 'w':
                    if (under)
                        snprintf(tmp, sizeof tmp, "%d.%d", under->group, under->number);
                    break;
                case 'n':
                    if (under)
                        value = under->bindings.event[16];
                    break;
                case 'f':
                    snprintf(tmp, sizeof tmp, "%d", p->from);
                    break;
                case 's':
                    snprintf(tmp, sizeof tmp, "%zu", strlen(p->message));
                    break;
                case 'm':
                    value = p->message;
                    break;
                case 'c':
                    snprintf(tmp, sizeof tmp, "%zu", d ? strlen(d->cut) : 0);
                    break;
                case 'C':
                    if (d)
                        value = d->cut;
                    break;
                case 'M':
                    snprintf(tmp, sizeof tmp, "%llu",
                             (unsigned long long)(SDL_GetTicks() / 10));
                    break;
                default:
                    tmp[0] = '%';
                    tmp[1] = *in;
                }
                size_t len = strlen(value);
                if (len >= sizeof(result) - used)
                    return false;
                memcpy(result + used, value, len);
                used += len;
                continue;
            }
            result[used++] = *in;
        }
    }
    result[used] = 0;
    app_input(p, result);
    return true;
}
#include "icons.inc"

// Only serve names from the distribution. Terminal input cannot open host files.
static void load_icon(Pane *p, int id) {
    if (id >= 1 && id <= MAX_MAPS) {
        for (size_t i = 0; i < SDL_arraysize(icons); i++) {
            if (strcmp(p->bytes, icons[i].name))
                continue;
            int w = icons[i].w, h = icons[i].h, stride = (w + 7) / 8;
            Bitmap *m = bitmap(w, h);
            if (!m)
                break;
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    if (icons[i].data[y * stride + x / 8] & (128 >> (x % 8)))
                        point(m, x, y, 15);
            free(p->maps[id]);
            p->maps[id] = m;
            char reply[48];
            snprintf(reply, sizeof(reply), "%d %d 1\n", w, h);
            send_text(p, reply);
            return;
        }
    }
    send_text(p, "\n");
}
static void downloaded(Pane *p) {
    int id = p->esc[0];
    p->bytes[p->received] = 0;
    if (p->payload == E_SEND) {
        dispatch_message(p);
        return;
    }
    if (p->payload == E_SNARF) {
        if (p->desktop) {
            memcpy(p->desktop->cut, p->bytes, p->received + 1);
            for (int i = 0; i < p->desktop->count; i++)
                notify(&p->desktop->p[i], 16);
        }
        return;
    }
    if (p->payload == E_STRING) {
        int x = SDL_max(0, sx(p, p->esc[1])), y = SDL_max(16, sy(p, p->esc[2]));
        if (id > 0 && !map(p, id))
            replace_map(p, id, x + 8 * p->received, y);
        Bitmap *target = map(p, id);
        if (target)
            for (int i = 0; i < p->received; i++)
                stamp_op(p->fonts[p->state.face], target, x + 8 * i, y - 16, p->bytes[i],
                         drawing(p));
        return;
    }
    // Named saves are private to this pane. Never resolve terminal data as a host path.
    if (p->payload == E_SMAP || p->payload == E_GMAP) {
        int i = 0;
        while (i < 8 && strcmp(p->files[i].name, p->bytes))
            i++;
        if (p->payload == E_SMAP) {
            if (p->received >= 128 || !p->bytes[0])
                return;
            Bitmap *copy = duplicate(map(p, p->esc_cnt ? id : 0));
            if (!copy)
                return;
            if (i == 8)
                i = p->next_file++ % 8;
            free(p->files[i].image);
            p->files[i].image = copy;
            strcpy(p->files[i].name, p->bytes);
            return;
        }
        if (i < 8 && p->files[i].image && id >= 1 && id <= MAX_MAPS) {
            Bitmap *copy = duplicate(p->files[i].image);
            if (!copy) {
                send_text(p, "\n");
                return;
            }
            free(p->maps[id]);
            p->maps[id] = copy;
            char reply[48];
            snprintf(reply, sizeof reply, "%d %d %d\n", copy->wide, copy->high, copy->depth);
            send_text(p, reply);
            return;
        }
        load_icon(p, id);
        return;
    }
    if (p->payload == E_FONT) {
        if (id > 0 && id < 100 && p->esc_cnt == 1) {
            const Face *face = find_face(p->bytes);
            if (face)
                p->fonts[id] = face;
        }
        return;
    }
    if (p->payload == E_GIMME) {
        app_input(p, p->bytes);
        return;
    }
    if (p->payload == E_EVENT) {
        if (id < -2 || id > 17)
            return;
        char *dst = p->bindings.event[id + 2];
        size_t start = p->esc_cnt == 2 ? strlen(dst) : 0;
        if (start + p->received < 128)
            memcpy(dst + start, p->bytes, p->received + 1);
        return;
    }
    if (id < 1 || id >= 8 || !p->received)
        return;
    char sep = p->bytes[0], *field[24], *from = p->bytes + 1;
    int count = 0;
    if (!sep)
        return;
    for (int i = 1; i < p->received; i++) {
        if (p->bytes[i] == sep) {
            if (count == 24)
                return;
            p->bytes[i] = 0;
            field[count++] = from;
            from = p->bytes + i + 1;
        }
    }
    if (count % 2 || from != p->bytes + p->received)
        return;
    AppMenu tmp = {.count = count / 2};
    for (int j = 0; j < tmp.count; j++) {
        if (strlen(field[j]) >= 48 || strlen(field[j + tmp.count]) >= 80)
            return;
        strcpy(tmp.label[j], field[j]);
        strcpy(tmp.action[j], field[j + tmp.count]);
    }
    p->bindings.menus[id] = tmp;
}
static void payload(Pane *p, unsigned char c) {
    State *s = &p->state;
    p->remaining--;
    if (p->payload == E_SEND || p->payload == E_STRING || p->payload == E_SNARF ||
        p->payload == E_SMAP || p->payload == E_GMAP || p->payload == E_FONT ||
        p->payload == E_MENU || p->payload == E_EVENT || p->payload == E_GIMME) {
        if (p->received < 2048)
            p->bytes[p->received++] = c;
        if (!p->remaining && p->received < 2048)
            downloaded(p);
    } else if (p->payload == E_GRUNCH) {
        int dx = (c >> 4) - 8, dy = (c & 15) - 8;
        if (!dx && !dy) {
            p->penup = true;
            return;
        }
        int x = SDL_clamp(s->gx + dx, -1000000, 1000000),
            y = SDL_clamp(s->gy + dy, -1000000, 1000000);
        if (!p->penup)
            vector(p, p->maps[0], s->gx, s->gy, x, y);
        s->gx = x;
        s->gy = y;
        p->penup = false;
    } else if (p->download) {
        int i = p->received++;
        if (p->download->depth == 8)
            bitmap_put(p->download, i % p->stride, i / p->stride, c);
        else
            for (int j = 0; j < 8; j++)
                if (c & (128 >> j))
                    point(p->download, (i % p->stride) * 8 + j, i / p->stride, 15);
        if (!p->remaining) {
            int *a = p->esc, dst = p->esc_cnt == 6 ? a[5] : 0;
            if (dst && !map(p, dst))
                replace_depth(p, dst, a[0], a[1], a[4]);
            bit_blit(map(p, dst), a[2], a[3], a[0], a[1], drawing(p), p->download, 0, 0);
            free(p->download);
            p->download = NULL;
        }
    }
}
static void command(Pane *p, unsigned char c) {
    int *a = p->esc, n = p->esc_cnt + 1, v = a[0], x = SDL_min(p->col, p->cols - 1),
        at = p->row * p->cols + x;
    Bitmap *m = p->maps[0];
    State *s = &p->state;
    switch (c) {
    case E_VI:
    case E_NOVI:
        s->vi = c == E_VI;
        break;
    case E_FCOLOR:
        s->fg = (unsigned char)v;
        break;
    case E_BCOLOR:
        s->bg = (unsigned char)v;
        break;
    case E_MOUSE:
        if (n == 2 && p->desktop && p->focused) {
            p->desktop->x = p->mouse_x = SDL_clamp(v, 0, WIDTH - 1);
            p->desktop->y = p->mouse_y = SDL_clamp(a[1], 0, HEIGHT - 1);
        }
        break;
    case E_BLEEP:
        if (n == 4 && p->desktop) {
            Desktop *d = p->desktop;
            d->flash_x = SDL_clamp(v, 0, WIDTH);
            d->flash_y = SDL_clamp(a[1], 0, HEIGHT);
            d->flash_w = SDL_clamp(a[2], 0, WIDTH - d->flash_x);
            d->flash_h = SDL_clamp(a[3], 0, HEIGHT - d->flash_y);
            d->flash_until = SDL_GetTicks() + 100;
        }
        break;
    case E_COLORPALETTE:
        palette_command(p, n);
        break;
    case E_MAKEWIN:
        make_window(p, n);
        break;
    case E_PUTSNARF:
        if (p->desktop)
            app_input(p, p->desktop->cut);
        break;
    case E_SEND:
    case E_STRING:
    case E_SNARF:
        if (a[n - 1] > 0) {
            p->remaining = a[n - 1];
            p->received = 0;
            p->payload = c;
        } else if (c == E_SNARF && p->desktop)
            p->desktop->cut[0] = 0;
        break;
    case E_SMAP:
        if (n <= 2 && a[n - 1] > 0) {
            p->payload = c;
            p->remaining = a[n - 1];
            p->received = 0;
        } else if (n > 2 && a[n - 1] > 0) {
            p->payload = 0;
            p->remaining = a[n - 1];
        }
        break;
    case E_GMAP:
        if (n == 2 && a[1] > 0) {
            p->payload = c;
            p->remaining = a[1];
            p->received = 0;
        } else
            send_text(p, "\n");
        break;
    case E_FONT:
        if (n == 1) {
            if (v == 0 || (v > 0 && v < 100 && p->fonts[v]))
                s->face = v;
            break;
        }
        /* fall through */
    case E_EVENT:
    case E_MENU:
    case E_LINK:
    case E_GIMME:
        if (n >= 3 && (c == E_MENU || c == E_LINK)) {
            int parent = abs(v), child = a[2];
            if (parent >= 8 || child >= 8)
                break;
            AppMenu *menu = &p->bindings.menus[parent];
            if (a[1] < 0)
                menu->page = SDL_max(0, child);
            else if (a[1] < menu->count)
                menu->link[a[1]] = SDL_max(0, child);
            menu->flags = n > 3 ? a[3] : 0;
            break;
        }
        if (n == 1 && c == E_MENU) {
            int id = abs(v);
            p->bindings.selected[v < 0] = id < 8 ? id : 0;
        } else if (n == 1 && c == E_EVENT) {
            if (v >= -2 && v <= 17)
                p->bindings.event[v + 2][0] = 0;
        } else if (a[n - 1] > 0) {
            p->payload = c;
            p->remaining = a[n - 1];
            p->received = 0;
        } else if (c == E_MENU && v > 0 && v < 8)
            p->bindings.menus[v].count = 0;
        break;
    case E_HALFWIN:
        if ((n == 4 || n == 5) && !p->wants_half && a[2] > 2 * BORDER && a[3] > 2 * BORDER) {
            memcpy(p->half, a, n * sizeof(int));
            if (n == 4)
                p->half[4] = s->face;
            p->wants_half = true;
        } else
            send_text(p, "\n");
        break;
    case E_SHAPE:
    case E_SIZE: {
        if (n != 4 && !(c == E_SIZE && n == 2))
            break;
        int cols = c == E_SHAPE ? (a[2] - 2 * BORDER) / 8 : a[n - 2];
        int rows = c == E_SHAPE ? (a[3] - 2 * BORDER) / 16 : a[n - 1];
        if (cols < 1 || rows < 1 || cols > MAX_COLS || rows > MAX_ROWS)
            break;
        if (cols != p->cols || rows != p->rows)
            resize_pane(p, cols, rows);
        p->x = SDL_clamp(n == 4 ? v : p->x, 0, WIDTH - pw(p));
        p->y = SDL_clamp(n == 4 ? a[1] : p->y, 0, HEIGHT - ph(p));
        break;
    }
    case E_TEXTREGION:
        p->tx = p->ty = p->tw = p->th = 0;
        if (n == 4 && a[0] >= 0 && a[1] >= 0 && a[2] >= 8 && a[3] >= 16) {
            p->tx = SDL_min((a[0] + 7) / 8, p->cols - 1);
            p->ty = SDL_min((a[1] + 15) / 16, p->rows - 1);
            p->tw = SDL_min(a[2] / 8, p->cols - p->tx);
            p->th = SDL_min(a[3] / 16, p->rows - p->ty);
        }
        p->col = p->tx;
        p->row = p->ty;
        break;
    case E_BITBLT:
        rop(p, n, a);
        break;
    case E_BITGET: {
        Bitmap *src = map(p, v);
        if (!src || n != 3 || a[1] <= 0 || a[2] < 0)
            break;
        int stride = (src->wide * src->depth + 7) / 8;
        int count = a[1], offset = a[2];
        if (offset > stride * src->high - count)
            break;
        char *reply = reserve_reply(p, (size_t)count);
        if (!reply)
            break;
        for (int i = offset; i < offset + count; i++) {
            int x = i % stride, y = i / stride;
            uint32_t word = src->data[y * src->stride + x / 4];
            reply[i - offset] = (char)(word >> (24 - (x % 4) * 8));
        }
        break;
    }
    case E_BITVALUE: {
        Bitmap *target = map(p, v);
        if (target && n == 4 && a[3] >= 0)
            bitmap_put(target, a[1], a[2], a[3]);
        else if (target && (n == 3 || (n == 4 && a[3] == -1))) {
            char value[8];
            snprintf(value, sizeof value, "%u\n", bitmap_value(target, a[1], a[2]));
            send_text(p, value);
        }
        break;
    }
    case E_BITCRT:
        if (n == 1)
            replace_map(p, v, 0, 0);
        else if (n == 3 || n == 4)
            replace_depth(p, v, sx(p, a[1]), sy(p, a[2]), n == 4 ? a[3] : SCREEN_DEPTH);
        break;
    case E_BITLOAD:
        if (n >= 5 && a[n - 1] > 0) {
            p->payload = c;
            p->remaining = a[n - 1];
            p->received = 0;
            if ((n == 6 || n == 7) && (a[4] == 1 || a[4] == SCREEN_DEPTH) && a[0] > 0 &&
                a[1] > 0 && p->remaining % a[1] == 0) {
                p->stride = p->remaining / a[1];
                if (p->stride >= (a[0] * a[4] + 7) / 8 &&
                    p->stride <= (a[0] * a[4] + 31) / 32 * 4)
                    p->download = bitmap_depth(a[0], a[1], a[4]);
            }
        }
        break;
    case E_GO:
        if (n == 2) {
            s->gx = v;
            s->gy = a[1];
        } else {
            s->gx = x * 8;
            s->gy = (p->row + 1) * 16;
        }
        break;
    case E_LINE:
        if (n == 2) {
            vector(p, m, s->gx, s->gy, v, a[1]);
            s->gx = v;
            s->gy = a[1];
        } else if (n == 4 || n == 5) {
            vector(p, n == 4 ? m : map(p, a[4]), v, a[1], a[2], a[3]);
            if (n == 4) {
                s->gx = a[2];
                s->gy = a[3];
            }
        } else if (n == 1) {
            p->col = SDL_clamp(sx(p, s->gx) / 8, 0, p->cols - 1);
            p->row = SDL_clamp(sy(p, s->gy) / 16 - 1, 0, p->rows - 1);
        }
        break;
    case E_GRUNCH:
        if ((n == 1 || n == 3) && a[n - 1] > 0) {
            if (n == 3) {
                s->gx = v;
                s->gy = a[1];
            }
            p->payload = c;
            p->remaining = a[n - 1];
            p->penup = false;
        }
        break;
    case E_CIRCLE:
        if (n == 1 || n == 3) {
            circle(m, sx(p, n == 1 ? s->gx : v), sy(p, n == 1 ? s->gy : a[1]),
                   scale(p, a[n - 1], (m->wide + m->high) / 2), drawing(p));
            p->circles++;
        } else if (n == 2 || n == 4 || n == 5) {
            int k = n == 2 ? 0 : 2;
            ellipse(n == 5 ? map(p, a[4]) : m, sx(p, k ? v : s->gx), sy(p, k ? a[1] : s->gy),
                    sx(p, a[k]), sy(p, a[k + 1]), drawing(p));
        } else if (n == 6 || n == 7) {
            arc(n == 7 ? map(p, a[6]) : m, sx(p, v), sy(p, a[1]), sx(p, a[2]), sy(p, a[3]),
                sx(p, a[4]), sy(p, a[5]), drawing(p));
        }
        break;
    case E_GETINFO:
        info(p, v);
        break;
    case E_PUSH:
    case E_POP:
        environment(p, v, c == E_PUSH);
        break;
    case E_SETMODE:
    case E_CLEARMODE:
        if (v == 17) {
            if (c == E_SETMODE && !p->overlay && p->depth < 16) {
                environment(p, P_WINDOW | P_CURSOR | P_COLOR | P_BITOP | P_FLAGS, true);
                p->overlay = p->depth;
                memset(p->cells, ' ', sizeof p->cells);
                bit_blit(m, 0, 0, m->wide, m->high, 0, NULL, 0, 0);
                p->row = p->col = 0;
            } else if (c == E_CLEARMODE && p->overlay && p->depth == p->overlay)
                environment(p, 0, false);
            break;
        }
        if (v >= 0 && v < 32) {
            if (c == E_SETMODE)
                s->modes |= 1u << v;
            else
                s->modes &= ~(1u << v);
        }
        if (v == M_OVERSTRIKE)
            s->overstrike = c == E_SETMODE;
        if (v == M_WOB)
            s->inverse = c == E_SETMODE;
        if (v == M_ACTIVATE)
            p->request = c == E_SETMODE ? 1 : -1;
        if (v == M_DUPKEY)
            s->dupkey = (c == E_SETMODE && n == 2) ? a[1] : 0;
        if (v == M_ABS)
            s->absolute = c == E_SETMODE;
        if (v == M_STANDOUT)
            s->reverse = c == E_SETMODE;
        if (v == M_NOWRAP)
            s->nowrap = c == E_SETMODE;
        break;
    case E_SETCURSOR:
        s->cursor = v;
        break;
    case E_MOVE:
        p->positioned = true;
        p->pen_x = sx(p, v) + (n == 1 ? p->col * 8 : 0);
        p->pen_y = n == 2 ? sy(p, a[1]) - 16 : p->row * 16;
        p->hide_cursor = n == 2 && sx(p, v) >= p->cols * 8;
        p->col = SDL_clamp((n == 1 ? p->col : 0) + sx(p, v) / 8, 0, p->cols - 1);
        if (n == 2)
            p->row = SDL_clamp(sy(p, a[1]) / 16 - 1, 0, p->rows - 1);
        break;
    case E_CUP:
        p->positioned = false;
        p->hide_cursor = false;
        if (n >= 2 && v >= 0 && v < p->cols && a[1] >= 0 && a[1] < p->rows) {
            p->col = v;
            p->row = a[1];
        }
        break;
    case E_ADDLINE:
    case E_DELETELINE:
        edit(p, p->row * p->cols, v, true, c == E_ADDLINE);
        break;
    case E_ADDCHAR:
    case E_DELETECHAR:
        edit(p, at, v, false, c == E_ADDCHAR);
        break;
    case E_CLEAREOL:
    case E_CLEAREOS:
        memset(p->cells + at, ' ',
               (c == E_CLEAREOS ? p->cols * p->rows : (p->row + 1) * p->cols) - at);
        bit_blit(m, x * 8, p->row * 16, m->wide, 16, indexed_op(0, p->state.fg, p->state.bg),
                 NULL, 0, 0);
        if (c == E_CLEAREOS)
            bit_blit(m, 0, (p->row + 1) * 16, m->wide, m->high,
                     indexed_op(0, p->state.fg, p->state.bg), NULL, 0, 0);
        break;
    case E_STANDOUT:
    case E_STANDEND:
        s->reverse = c == E_STANDOUT;
        break;
    case E_UPLINE:
        if (p->row)
            p->row--;
        break;
    case E_DOWN:
        advance(p);
        break;
    case E_RIGHT:
        if (p->col < p->cols - 1)
            p->col++;
        break;
    }
}
static void accept_byte(Pane *p, unsigned char c) {
    if (p->remaining) {
        payload(p, c);
        return;
    }
    if (c == ESC) {
        p->flags = W_ESCAPE;
        p->esc_cnt = 0;
        p->esc[0] = 0;
        p->ansi = p->bad = false;
        return;
    }
    if (p->flags & W_ESCAPE) {
        if (c == '[') {
            p->ansi = true;
            return;
        }
        p->flags &= ~W_ESCAPE;
        switch (c) {
#include "escape.inc"
        default:
            if (!p->bad) {
                if (!p->ansi)
                    command(p, c);
                else if (c == 'K')
                    command(p, E_CLEAREOL);
                else if (c == 'D')
                    p->col = SDL_max(0, p->col - SDL_max(1, p->esc[0]));
                else if (c == 'C')
                    p->col = SDL_min(p->cols - 1, p->col + SDL_max(1, p->esc[0]));
            }
            p->flags = 0;
        }
        if (p->bad)
            p->flags |= W_ESCAPE;
        if (p->bad && c != '-' && c != ';' && c != ',' && (c < '0' || c > '9'))
            p->flags = 0;
        return;
    }
    if (c < 32)
        p->positioned = false;
    switch (c) {
    case '\r':
        p->col = p->tx;
        break;
    case '\n':
        advance(p);
        break;
    case '\b':
        if (p->col)
            p->col--;
        break;
    case '\t':
        p->col = SDL_min(p->cols, (p->col / 8 + 1) * 8);
        break;
    case '\f':
        memset(p->cells, ' ', p->rows * p->cols);
        bit_blit(p->maps[0], 0, 0, p->cols * 8, p->rows * 16,
                 indexed_op(0, p->state.fg, p->state.bg), NULL, 0, 0);
        p->col = p->row = 0;
        break;
    default:
        if (c < 32 || c >= 127)
            return;
        if (p->tw && p->col >= p->tx + p->tw) {
            p->positioned = false;
            p->col = p->tx;
            advance(p);
        }
        if (p->col == p->cols) {
            if (p->state.nowrap)
                return;
            p->positioned = false;
            p->col = 0;
            advance(p);
        }
        if (SCREEN_DEPTH == 8 && !p->state.overstrike) {
            int x = p->positioned ? p->pen_x : p->col * 8,
                y = p->positioned ? p->pen_y : p->row * 16;
            int op = indexed_op(12, p->state.reverse ? p->state.bg : p->state.fg,
                                p->state.reverse ? p->state.fg : p->state.bg);
            bit_blit(p->maps[0], x, y, 8, 16, op & ~15, NULL, 0, 0);
            stamp_op(p->fonts[p->state.face], p->maps[0], x, y, c, op);
            if (p->positioned && p->pen_x < WIDTH)
                p->pen_x += 8;
        } else if (p->positioned && !p->state.overstrike) {
            bool reverse = p->state.reverse;
            bit_blit(p->maps[0], p->pen_x, p->pen_y, 8, 16, reverse ? 15 : 0, NULL, 0, 0);
            stamp_op(p->fonts[p->state.face], p->maps[0], p->pen_x, p->pen_y, c,
                     reverse ? 0 : 15);
            if (p->pen_x < WIDTH)
                p->pen_x += 8;
        } else if (p->state.overstrike) {
            stamp_op(p->fonts[p->state.face], p->maps[0], p->pen_x, p->pen_y, c, drawing(p));
            if (p->pen_x < WIDTH)
                p->pen_x += 8;
        } else
            stamp(p->fonts[p->state.face], p->maps[0], p->col, p->row, c, p->state.reverse);
        p->cells[p->row * p->cols + p->col++] = c | (p->state.reverse ? 128 : 0);
    }
}
void consume(Pane *p, const char *buf, size_t len) {
    if (!p->maps[0]) {
        p->maps[0] = bitmap_depth(p->cols * 8, p->rows * 16, SCREEN_DEPTH);
        if (!p->maps[0])
            return;
        p->state.op = 12;
        p->state.fg = p->state.ink = 1;
    }
    while (len--) {
        Pane *target = p->selected ? group_window(p, p->selected) : p;
        if (!target) {
            p->selected = 0;
            target = p;
        }
        if (target != p && !target->maps[0])
            consume(target, "", 0);
        if (!target->maps[0])
            return;
        accept_byte(target, (unsigned char)*buf++);
    }
}
void resize_pane(Pane *p, int cols, int rows) {
    Bitmap *next = bitmap_depth(cols * 8, rows * 16, SCREEN_DEPTH);
    if (!next)
        return;
    unsigned char old[CAPACITY];
    memcpy(old, p->cells, sizeof(old));
    memset(p->cells, ' ', sizeof(p->cells));
    int skip = SDL_max(0, p->row - rows + 1);
    for (int i = 0; i < rows && i + skip < p->rows; i++)
        memcpy(p->cells + i * cols, old + (i + skip) * p->cols, SDL_min(cols, p->cols));
    if (p->maps[0])
        bit_blit(next, 0, 0, cols * 8, rows * 16, 12, p->maps[0], 0, skip * 16);
    free(p->maps[0]);
    p->maps[0] = next;
    p->tx = p->ty = p->tw = p->th = 0;
    p->cols = cols;
    p->rows = rows;
    p->row -= skip;
    p->col = SDL_min(p->col, cols - 1);
    struct winsize size = {rows, cols, cols * 8, rows * 16};
    if (p->fd >= 0)
        ioctl(p->fd, TIOCSWINSZ, &size);
}
bool start(Pane *p, bool test) {
    struct winsize size = {p->rows, p->cols, p->cols * 8, p->rows * 16};
    memset(p->cells, ' ', (p->rows * p->cols));
    const char *shell = test ? "/bin/sh" : getenv("MGR_SHELL");
    if (!shell || *shell != '/')
        shell = "/bin/sh";
    p->pid = forkpty(&p->fd, NULL, NULL, &size);
    if (p->pid < 0)
        return false;
    if (!p->pid) {
        execl(shell, shell, "-i", (char *)NULL);
        _exit(127);
    }
    return fcntl(p->fd, F_SETFD, FD_CLOEXEC) >= 0 && fcntl(p->fd, F_SETFL, O_NONBLOCK) >= 0;
}
void send_text(Pane *p, const char *s) {
    size_t n = strlen(s);
    char *dst = reserve_reply(p, n);
    if (dst)
        memcpy(dst, s, n);
}
// A half window hands a new slave PTY to the requesting client. Keep the slave
// alive until the first output arrives, or until an abandoned request expires.
bool half_window(Pane *parent, Pane *next) {
    int *a = parent->half;
    int cols = SDL_clamp((a[2] - 2 * BORDER) / 8, 1, MAX_COLS);
    int rows = SDL_clamp((a[3] - 2 * BORDER) / 16, 1, MAX_ROWS);
    parent->wants_half = false;
    int master, slave;
    struct winsize size = {rows, cols, cols * 8, rows * 16};
    if (!next || openpty(&master, &slave, NULL, NULL, &size) < 0) {
        send_text(parent, "\n");
        return false;
    }
    char name[32];
    if (ttyname_r(slave, name, sizeof(name) - 1) || fcntl(master, F_SETFD, FD_CLOEXEC) < 0 ||
        fcntl(slave, F_SETFD, FD_CLOEXEC) < 0 || fcntl(master, F_SETFL, O_NONBLOCK) < 0) {
        close(master);
        close(slave);
        send_text(parent, "\n");
        return false;
    }
    *next = (Pane){.fd = master,
                   .slave = slave,
                   .client_pty = true,
                   .cols = cols,
                   .rows = rows,
                   .deadline = SDL_GetTicks() + 10000};
    next->desktop = parent->desktop;
    if (next->desktop)
        next->group = ++next->desktop->serial;
    next->x = SDL_clamp(a[0], 0, WIDTH - pw(next));
    next->y = SDL_clamp(a[1], 0, HEIGHT - ph(next));
    memset(next->cells, ' ', cols * rows);
    memcpy(next->fonts, parent->fonts, sizeof(next->fonts));
    if (a[4] > 0 && a[4] < 100 && next->fonts[a[4]])
        next->state.face = a[4];
    strcat(name, "\n");
    send_text(parent, name);
    return true;
}
bool pump(Pane *p) {
    if (p->deadline && SDL_GetTicks() >= p->deadline) {
        close(p->slave);
        p->deadline = 0;
    }
    if (p->fd < 0)
        return false;
    if (p->pending) {
        char *queue = p->large ? p->large : p->input;
        ssize_t n = write(p->fd, queue, p->pending);
        if (n > 0) {
            p->pending -= n;
            memmove(queue, queue + n, p->pending);
            if (!p->pending) {
                free(p->large);
                p->large = NULL;
                p->capacity = 0;
            }
        }
    }
    bool changed = false;
    for (int i = 0; i < 8; i++) {
        char buf[4096];
        ssize_t n = read(p->fd, buf, sizeof(buf));
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
            break;
        if (n <= 0) {
            close(p->fd);
            p->fd = -1;
            return true;
        }
        if (p->deadline) {
            close(p->slave);
            p->deadline = 0;
        }
        consume(p, buf, (size_t)n);
        changed = true;
    }
    return changed;
}
void finish(Pane *p) {
    free(p->large);
    p->large = NULL;
    p->capacity = p->pending = 0;
    while (p->depth)
        discard(&p->stack[--p->depth]);
    for (int i = 0; i < 8; i++) {
        free(p->files[i].image);
        p->files[i].image = NULL;
    }
    for (int i = 0; i <= MAX_MAPS; i++) {
        free(p->maps[i]);
        p->maps[i] = NULL;
    }
    free(p->download);
    p->download = NULL;
    if (p->pid <= 0) {
        if (p->deadline)
            close(p->slave);
        if (p->client_pty && p->fd >= 0)
            close(p->fd);
        return;
    }
    if (p->fd >= 0)
        close(p->fd);
    kill(p->pid, SIGHUP);
    for (int i = 0; i < 30; i++) {
        pid_t result = waitpid(p->pid, NULL, WNOHANG);
        if (result == p->pid || (result < 0 && errno == ECHILD))
            return;
        SDL_Delay(10);
    }
    kill(p->pid, SIGKILL);
    while (waitpid(p->pid, NULL, 0) < 0 && errno == EINTR) {
    }
}
