// Window numbers are local to a PTY. Pane addresses change when a pane is raised.
#include "mgr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "window.h"

Pane *group_window(Pane *p, int number) {
    Desktop *d = p->desktop;
    if (!d)
        return number == p->number ? p : NULL;
    for (int i = 0; i < d->count; i++) {
        Pane *q = d->p + i;
        if (q->group == p->group && q->number == number && !q->deleted)
            return q;
    }
    return NULL;
}
Pane *primary(Pane *p) {
    Pane *owner = p->number ? group_window(p, 0) : p;
    return owner ? owner : p;
}
void make_window(Pane *p, int n) {
    Desktop *d = p->desktop;
    Pane *owner = primary(p);
    int *a = p->esc;
    if (n <= 2) {
        Pane *target = group_window(p, a[0]);
        if (!target)
            return;
        if (n == 1)
            owner->selected = a[0];
        else if (target->number) {
            target->deleted = true;
            if (owner->selected == target->number)
                owner->selected = 0;
        }
        return;
    }
    if ((n != 4 && n != 5) || !d || d->count >= LIMIT || a[2] <= 2 * BORDER ||
        a[3] <= 2 * BORDER) {
        send_text(p, "\n");
        return;
    }
    int id = 1;
    while (group_window(p, id))
        id++;
    if (n == 5)
        id = a[4];
    if (id <= 0 || group_window(p, id)) {
        send_text(p, "\n");
        return;
    }
    Pane *q = d->p + d->count++;
    *q = (Pane){.desktop = d,
                .group = p->group,
                .number = id,
                .fd = -1,
                .cols = SDL_clamp((a[2] - 2 * BORDER) / 8, 1, MAX_COLS),
                .rows = SDL_clamp((a[3] - 2 * BORDER) / 16, 1, MAX_ROWS),
                .request = 1};
    q->x = SDL_clamp(a[0], 0, WIDTH - pw(q));
    q->y = SDL_clamp(a[1], 0, HEIGHT - ph(q));
    memset(q->cells, ' ', sizeof q->cells);
    memcpy(q->fonts, p->fonts, sizeof q->fonts);
    char reply[32];
    snprintf(reply, sizeof reply, "%d\n", id);
    send_text(p, reply);
}

bool list_windows(Pane *p, int type) {
    Desktop *d = p->desktop;
    if (!d || (type != G_ALL && type != G_ALLMINE && type != G_NOTIFY && type != G_ID))
        return false;
    int count = 0;
    char buf[256];
    for (int i = 0; i < d->count; i++) {
        Pane *q = &d->p[i];
        if (q->deleted)
            continue;
        if (q->group == p->group)
            count++;
        if (type == G_ID || (type == G_ALLMINE && q->group != p->group))
            continue;
        if (type == G_NOTIFY) {
            const char *text = q->bindings.event[14 + 2];
            if (!*text)
                continue;
            snprintf(buf, sizeof buf, "%d.%d %zu %s\n", q->group, q->number, strlen(text),
                     text);
        } else {
            char status = q->covered ? 'o' : 'e';
            if (p == q)
                status -= 'a' - 'A';
            snprintf(buf, sizeof buf, "%d %d %d %d %02d %d %c %d\n", q->x, q->y, pw(q), ph(q),
                     q->group % 100, q->number, status, q->group);
        }
        send_text(p, buf);
    }
    snprintf(buf, sizeof buf, "%d %d\n", p->number, count);
    send_text(p, type == G_ID ? buf : "\n");
    return true;
}
void dispatch_message(Pane *p) {
    Desktop *d = p->desktop;
    if (!d)
        return;
    for (int i = 0; i < d->count; i++) {
        Pane *q = &d->p[i];
        if (q->deleted || (p->esc_cnt && q->group != p->esc[0]))
            continue;
        q->from = p->group;
        memcpy(q->message, p->bytes, p->received + 1);
        notify(q, 13);
        if (p->esc_cnt)
            break;
    }
}

// Use a bounded queue even for a full 2048 x 2048 bitmap. Preserve ordering
// between binary replies, keyboard input and subsequent terminal queries.
char *reserve_reply(Pane *p, size_t count) {
    p = primary(p);
    if (count > 4194304 - p->pending)
        return NULL;
    size_t need = p->pending + count;
    if (need > sizeof p->input && need > p->capacity) {
        bool initial = !p->large;
        char *buf = realloc(p->large, need);
        if (!buf)
            return NULL;
        if (initial)
            memcpy(buf, p->input, p->pending);
        p->large = buf;
        p->capacity = need;
    }
    char *end = (p->large ? p->large : p->input) + p->pending;
    p->pending = need;
    return end;
}

void palette_command(Pane *p, int n) {
    Desktop *d = p->desktop;
    if (!d)
        return;
    int *a = p->esc, idx = a[0];
    char reply[80] = "\n";
    if (n == 1 && idx < 0) {
        for (int i = 2; i < 256; i++)
            if (!d->allocated[i]) {
                d->allocated[i] = true;
                snprintf(reply, sizeof reply, "YOURCOLOR %d\n", i);
                break;
            }
    } else if (n == 2) {
        for (int i = SDL_max(2, idx); i <= SDL_min(255, a[1]); i++)
            d->allocated[i] = false;
        return;
    } else {
        if (n == 4 || n == 5) {
            int *rgb = a + n - 4, max = rgb[3];
            if (max <= 0)
                return;
            uint32_t color = 0;
            for (int k = 0; k < 3; k++)
                color = (color << 8) | (SDL_clamp(rgb[k], 0, max) * 255 / max);
            if (n == 5) {
                if (idx >= 0 && idx < 256)
                    d->palette[idx] = color;
                return;
            }
            int best = INT32_MAX;
            for (int i = 0; i < 256; i++) {
                int diff = 0;
                for (int j = 0; j <= 16; j += 8) {
                    int delta = (int)((color >> j) & 255) - (int)((d->palette[i] >> j) & 255);
                    diff += delta * delta;
                }
                if (diff < best) {
                    best = diff;
                    idx = i;
                }
            }
        }
        if (idx >= 0 && idx < 256) {
            uint32_t c = d->palette[idx];
            snprintf(reply, sizeof reply, "COLOR %d %u %u %u 255\n", idx, c >> 16,
                     (c >> 8) & 255, c & 255);
        }
    }
    send_text(p, reply);
}
