#include <stdlib.h>
#include <unistd.h>
#include "mgr.h"
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <string.h>

// data.c, configuration without STRETCH. Only supported confirmation actions.
const char *entry(Desktop *d, Menu m, int i) {
    if (m == APP)
        return i < d->popup.count ? d->popup.label[i] : NULL;
    static const char *const labels[][8] = {
        [NONE] = {NULL},
        [ACTIVE] = {"reshape", "move", "cut", "paste", "bury", "- - - -", "destroy"},
        [ROOT] = {"new window", "redraw", "quit"},
        [FULL] = {"redraw", "quit"},
        [CONFIRM] = {"cancel", "- - - -", "really quit"}};
    return labels[m][i];
}
static void reset(Desktop *d) {
    d->menu = NONE;
    d->mode = IDLE;
    d->button = 0;
    d->app_button = 0;
    d->emulate_middle = false;
    d->sweep = false;
    d->first = d->last = -1;
}
static void raise_pane(Desktop *d, int i) {
    Pane tmp = d->p[i];
    memmove(d->p + 1, d->p, i * sizeof(Pane));
    d->p[0] = tmp;
}
static void remove_pane(Desktop *d, int i) {
    Pane *victim = &d->p[i];
    if (victim->number) {
        Pane *owner = primary(victim);
        if (owner->selected == victim->number)
            owner->selected = 0;
    } else {
        for (int j = 0; j < d->count; j++)
            if (d->p[j].group == victim->group)
                d->p[j].deleted = true;
    }
    finish(victim);
    d->count--;
    memmove(d->p + i, d->p + i + 1, (d->count - i) * sizeof(Pane));
    reset(d);
}
static bool create(Desktop *d, int x, int y, int cols, int rows) {
    if (d->count >= LIMIT)
        return false;
    Pane *p = &d->p[d->count];
    *p = (Pane){.x = x, .y = y, .cols = cols, .rows = rows, .fd = -1};
    p->desktop = d;
    p->group = ++d->serial;
    if (!start(p, d->test)) {
        perror("PTY");
        finish(p);
        return false;
    }
    raise_pane(d, d->count);
    d->count++;
    return true;
}
static void track(Desktop *d) {
    for (int i = 0; i < d->count; i++) {
        Pane *p = &d->p[i];
        p->mouse_x = d->x;
        p->mouse_y = d->y;
        p->buttons = d->button == 1 ? 4 : d->button == 3 ? 1 : d->button;
        bool covered = false;
        for (int j = 0; j < i; j++) {
            Pane *q = &d->p[j];
            if (p->x < q->x + pw(q) && p->x + pw(p) > q->x && p->y < q->y + ph(q) &&
                p->y + ph(p) > q->y)
                covered = true;
        }
        if (covered != p->covered) {
            p->covered = covered;
            notify(p, covered ? EV_COVER : EV_UNCOVER);
        }
        if (p->focused != (i == 0)) {
            p->focused = i == 0;
            notify(p, i == 0 ? EV_FOCUS : EV_BLUR);
        }
    }
}
static void bury(Desktop *d, int index) {
    Pane tmp = d->p[index];
    memmove(d->p + index, d->p + index + 1, (d->count - index - 1) * sizeof(Pane));
    d->p[d->count - 1] = tmp;
}
static bool service(Desktop *d) {
    bool dirty = false;
    track(d);
    if (d->flash_until && SDL_GetTicks() >= d->flash_until) {
        d->flash_until = 0;
        dirty = true;
    }
    for (int i = d->count - 1; i >= 0; i--) {
        dirty |= pump(&d->p[i]);
        if (d->p[i].deleted || (!d->p[i].number && d->p[i].fd < 0)) {
            remove_pane(d, i);
            dirty = true;
        }
    }
    if (!d->menu && !d->button && !d->mode)
        for (int i = 0; i < d->count; i++) {
            if (d->p[i].wants_half) {
                if (half_window(&d->p[i], d->count < LIMIT ? &d->p[d->count] : NULL)) {
                    raise_pane(d, d->count);
                    d->count++;
                }
                return true;
            }
            int request = d->p[i].request;
            if (!request)
                continue;
            d->p[i].request = 0;
            if (request > 0)
                raise_pane(d, i);
            else
                bury(d, i);
            dirty = true;
            break;
        }
    return dirty;
}
static int cell(Pane *p, int x, int y) {
    return SDL_clamp((y - p->y - BORDER) / 16, 0, p->rows - 1) * p->cols +
           SDL_clamp((x - p->x - BORDER) / 8, 0, p->cols - 1);
}
static void copy(Desktop *d) {
    if (d->first < 0)
        return;
    int lo = SDL_min(d->first, d->last), hi = SDL_max(d->first, d->last);
    char *out = d->cut + (d->append ? strlen(d->cut) : 0), *end = d->cut + sizeof(d->cut) - 1;
    for (int i = lo; i <= hi && out < end; i++) {
        if (i != lo && i % d->p[0].cols == 0)
            *out++ = '\n';
        if (out < end)
            *out++ = d->p[0].cells[i] & 127;
    }
    *out = 0;
    SDL_SetClipboardText(d->cut);
}
static void paste(Desktop *d) {
    char *s = SDL_GetClipboardText();
    // Paste one printable line only. Never submit a command automatically.
    char line[4096];
    size_t n = 0;
    const char *src = s && *s ? s : d->cut;
    while (*src && *src != '\n' && *src != '\r' && n < sizeof(line) - 1) {
        if (*src >= 32 && *src < 127)
            line[n++] = *src;
        src++;
    }
    line[n] = 0;
    send_text(&d->p[0], line);
    SDL_free(s);
}
static void menu(Desktop *d, Menu kind) {
    d->menu = kind;
    d->hover = 0;
    d->items = 0;
    d->mw = 0;
    while (entry(d, kind, d->items)) {
        int width = 2 * MB + 2 + 8 * (int)strlen(entry(d, kind, d->items));
        if (kind == APP && d->popup.link[d->items])
            width += 16;
        d->mw = SDL_max(d->mw, width);
        d->items++;
    }
    d->anchor_x = d->x;
    d->anchor_y = d->y;
    d->mx = SDL_min(d->x, WIDTH - d->mw);
    d->my = SDL_clamp(d->y, ITEM_H + HOT, HEIGHT - ITEM_H * (d->items + 1) - 2 * MB);
}
static void choose(Desktop *d) {
    Menu kind = d->menu;
    int n = d->hover;
    reset(d);
    if (n < 0)
        return;
    if (kind == APP) {
        app_input(d->p, d->popup.action[n]);
        return;
    }
    if (kind == CONFIRM) {
        if (n == 2)
            d->quit = true;
        return;
    }
    if (kind == ROOT || kind == FULL) {
        if (kind == FULL)
            n++;
        if (n == 0)
            d->mode = NEW;
        if (n == 1)
            for (int i = 0; i < d->count; i++)
                notify(&d->p[i], EV_REDRAW);
        if (n == 2)
            menu(d, CONFIRM);
        return;
    }
    switch (n) {
    case 0:
        d->mode = RESHAPE;
        break;
    case 1:
        d->mode = MOVE;
        d->bx = d->p[0].x;
        d->by = d->p[0].y;
        d->anchor_x = d->x;
        d->anchor_y = d->y;
        break;
    case 2:
        d->mode = CUT;
        break;
    case 3:
        paste(d);
        break;
    case 4:
        bury(d, 0);
        break;
    case 6:
        remove_pane(d, 0);
        break;
    }
}
static void motion(Desktop *d, int x, int y) {
    d->visible = true;
    d->x = SDL_clamp(x, 0, WIDTH - 1);
    d->y = SDL_clamp(y, 0, HEIGHT - 1);
    if (d->menu) {
        int dy = d->y - d->anchor_y + ITEM_H / 2;
        d->hover = dy < 0 || dy >= ITEM_H * d->items ? -1 : dy / ITEM_H;
        if (d->menu == APP) {
            int dx = d->x - d->anchor_x;
            int next = 0;
            if (dx < -d->mw / 2 && d->level)
                next = d->parent[--d->level];
            else if (d->level < 8) {
                int child =
                    dy >= ITEM_H * d->items
                        ? d->popup.page
                        : (d->hover >= 0 && dx > d->mw / 2 ? d->popup.link[d->hover] : 0);
                if (child > 0 && child < 8 && d->p[0].bindings.menus[child].count) {
                    d->parent[d->level++] = d->current;
                    next = child;
                }
            }
            if (next && d->p[0].bindings.menus[next].count) {
                d->current = next;
                d->popup = d->p[0].bindings.menus[next];
                menu(d, APP);
            }
        }
    } else if (d->mode == MOVE) {
        d->bx = SDL_clamp(d->p[0].x + d->x - d->anchor_x, 0, WIDTH - pw(d->p));
        d->by = SDL_clamp(d->p[0].y + d->y - d->anchor_y, 0, HEIGHT - ph(d->p));
    } else if (d->sweep && d->mode == CUT)
        d->last = cell(d->p, d->x, d->y);
}
static void press(Desktop *d, int button) {
    if (d->button)
        return;
    d->button = button;
    if (d->menu)
        return;
    if (d->mode == MOVE) {
        d->p[0].x = d->bx;
        d->p[0].y = d->by;
        notify(d->p, EV_MOVE);
        reset(d);
        return;
    }
    if (d->mode) {
        d->sweep = true;
        d->anchor_x = d->x;
        d->anchor_y = d->y;
        if (d->mode == CUT) {
            d->first = d->last = cell(d->p, d->x, d->y);
            d->append = button != SDL_BUTTON_LEFT;
        }
        return;
    }
    int i = 0;
    while (i < d->count && (d->x < 2 || !inside(&d->p[i], d->x, d->y)))
        i++;
    if (i == d->count) {
        if (button != SDL_BUTTON_MIDDLE)
            menu(d, d->count == LIMIT ? FULL : ROOT);
    } else if (i)
        raise_pane(d, i);
    else if (button == SDL_BUTTON_MIDDLE || button == SDL_BUTTON_RIGHT) {
        Pane *p = d->p;
        track(d);
        int b = button == SDL_BUTTON_RIGHT ? 1 : 2;
        if (b == 1 && p->state.vi) {
            int x = (d->x - p->x - BORDER) / 8 - p->tx, y = (d->y - p->y - BORDER) / 16 - p->ty;
            char action[32];
            snprintf(action, sizeof action, "%dH%d|", y + 1, x + 1);
            if (x >= 0 && x < (p->tw ? p->tw : p->cols))
                app_input(p, y < 0 ? "\025" : y >= (p->th ? p->th : p->rows) ? "\004" : action);
            return;
        }
        int id = p->bindings.selected[b == 1];
        bool fired = notify(p, b);
        if (p->bindings.menus[id].count) {
            d->current = id;
            d->level = 0;
            d->popup = p->bindings.menus[id];
            d->app_button = b;
            menu(d, APP);
        } else if (fired || p->bindings.event[2 - b][0])
            d->app_button = b;
        else if (button == SDL_BUTTON_MIDDLE)
            paste(d);
        else
            menu(d, ACTIVE);
    } else
        menu(d, ACTIVE);
}
static void release(Desktop *d, int button) {
    if (button != d->button)
        return;
    if (d->app_button) {
        track(d);
        notify(d->p, -d->app_button);
        if (d->menu != APP) {
            reset(d);
            return;
        }
    }
    if (d->menu) {
        choose(d);
        return;
    }
    if (d->sweep) {
        if (d->mode == CUT)
            copy(d);
        else {
            int x = SDL_min(d->x, d->anchor_x), y = SDL_min(d->y, d->anchor_y);
            int cols = (SDL_abs(d->x - d->anchor_x) - 2 * BORDER) / 8;
            int rows = (SDL_abs(d->y - d->anchor_y) - 2 * BORDER) / 16;
            if (cols >= 5 && rows >= 2) {
                if (d->mode == NEW)
                    create(d, x, y, cols, rows);
                else {
                    d->p[0].x = x;
                    d->p[0].y = y;
                    resize_pane(d->p, cols, rows);
                    notify(d->p, EV_SHAPE);
                }
            }
        }
    }
    reset(d);
}
static void event(Desktop *d, SDL_Event *e) {
    Pane *p = d->p;
    switch (e->type) {
    case SDL_EVENT_QUIT:
        d->quit = true;
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        d->visible = false;
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (d->app_button)
            notify(p, -d->app_button);
        reset(d);
        d->visible = false;
        break;
    case SDL_EVENT_MOUSE_MOTION:
        motion(d, e->motion.x, e->motion.y);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        // Release commits the last highlighted row. A queued pre-warp button
        // coordinate must never select a different command.
        if (!d->menu)
            motion(d, e->button.x, e->button.y);
        if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            if (!d->button)
                d->emulate_middle =
                    e->button.button == SDL_BUTTON_LEFT && (SDL_GetModState() & SDL_KMOD_ALT);
            press(d, d->emulate_middle ? SDL_BUTTON_MIDDLE : e->button.button);
        } else {
            release(d, d->emulate_middle && e->button.button == SDL_BUTTON_LEFT
                           ? SDL_BUTTON_MIDDLE
                           : e->button.button);
        }
        break;
    case SDL_EVENT_TEXT_INPUT:
        if (d->count && !d->menu && !d->mode &&
            !(SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
            send_text(p, e->text.text);
            if (p->state.dupkey && e->text.text[0] == p->state.dupkey && !e->text.text[1])
                send_text(p, e->text.text);
        }
        break;
    case SDL_EVENT_KEY_DOWN: {
        SDL_Keycode k = e->key.key;
        SDL_Keymod m = e->key.mod;
        if (k == SDLK_ESCAPE && (d->mode || d->menu)) {
            if (d->app_button)
                notify(p, -d->app_button);
            reset(d);
            break;
        }
        if ((m & SDL_KMOD_GUI) || ((m & SDL_KMOD_CTRL) && (m & SDL_KMOD_SHIFT))) {
            if (k == SDLK_Q)
                menu(d, CONFIRM);
            if (k == SDLK_C)
                copy(d);
            if (k == SDLK_V && d->count)
                paste(d);
        } else if (!d->count || d->mode || d->menu)
            break;
        else if ((m & SDL_KMOD_CTRL) && k >= SDLK_A && k <= SDLK_Z) {
            char control[] = {(char)(k - SDLK_A + 1), 0};
            send_text(p, control);
        } else
            switch (k) {
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                send_text(p, "\r");
                break;
            case SDLK_BACKSPACE:
                send_text(p, "\177");
                break;
            case SDLK_TAB:
                send_text(p, "\t");
                break;
            case SDLK_ESCAPE:
                send_text(p, "\033");
                break;
            case SDLK_UP:
                send_text(p, "\033[A");
                break;
            case SDLK_DOWN:
                send_text(p, "\033[B");
                break;
            case SDLK_RIGHT:
                send_text(p, "\033[C");
                break;
            case SDLK_LEFT:
                send_text(p, "\033[D");
                break;
            }
    }
    }
}
#include "../tests/desktop.inc"
#include "../tests/clients.inc"
#include "../tests/interactive.inc"
#include "../tests/blit.inc"
int main(int argc, char **argv) {
#ifdef MGR_COLOR
    if (argc == 2 && !strcmp(argv[1], "--test-color"))
        return color_test();
#endif
    if (argc == 2 && !strcmp(argv[1], "--test-blit"))
        return blit_test() || protocol_test();
    bool startup_test = argc == 3 && !strcmp(argv[1], "--test-startup");
    const char *record = argc == 3 && !strcmp(argv[1], "--record-startup") ? argv[2] : NULL;
    bool interactive = argc >= 2 && (record || !strcmp(argv[1], "--interactive") ||
                                     !strcmp(argv[1], "--test-interactive"));
    bool testing = interactive && !record && strcmp(argv[1], "--interactive");
    bool preview = argc == 3 && !strcmp(argv[1], "--preview");
    bool demo = preview || (argc == 2 && !strcmp(argv[1], "--demo"));
    bool extended = argc == 2 && !strcmp(argv[1], "--test-extra");
    bool clients = extended || (argc == 2 && !strcmp(argv[1], "--test-clients"));
    bool test = argc == 2 && !strcmp(argv[1], "--test");
    if (test || preview || testing || record || startup_test) {
        SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
        SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "software", SDL_HINT_OVERRIDE);
    }
    static Desktop d;
    d.test = test;
    for (unsigned i = 0; i < 256; i++)
        d.palette[i] = (255 - i) * 0x010101u;
    d.palette[1] = 0;
#ifdef MGR_COLOR
    color_palette(d.palette);
#endif
    reset(&d);
    const char *base = SDL_GetBasePath();
    if (base) {
        const char *path = getenv("PATH");
        char *updated = NULL;
        if (SDL_asprintf(&updated, "%s:%s", base, path ? path : "/usr/bin:/bin") >= 0) {
            SDL_setenv_unsafe("PATH", updated, 1);
            SDL_free(updated);
        }
    }
    SDL_setenv_unsafe("TERM", "mgr", 1);
    SDL_setenv_unsafe("PS1", "$ ", 1);
    if (clients)
        return !base || chdir(base) || clients_test(extended);
    SDL_Window *w = NULL;
    SDL_Renderer *r = NULL;
    SDL_Texture *tex = NULL;
    int status = 1;
    if (!SDL_Init(SDL_INIT_VIDEO) ||
        !SDL_CreateWindowAndRenderer(SCREEN_DEPTH == 8 ? "MGR Color 0.69" : "MGR 0.69", WIDTH,
                                     HEIGHT, SDL_WINDOW_RESIZABLE, &w, &r))
        goto done;
    tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, WIDTH,
                            HEIGHT);
    if (!tex || !SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST) ||
        !SDL_SetRenderLogicalPresentation(r, WIDTH, HEIGHT, SDL_LOGICAL_PRESENTATION_LETTERBOX))
        goto done;
    if (!test && !preview && !testing) {
        SDL_HideCursor();
        if (!opening(&d, r, tex, startup_test, startup_test ? argv[2] : record))
            goto done;
        if (d.quit || startup_test) {
            status = startup_test && d.quit;
            goto done;
        }
    }
    if (interactive) {
        const char *dir = SDL_GetBasePath();
        if (!dir || chdir(dir))
            goto done;
        d.test = true;
        if (!create(&d, 42, 46, 67, 49) || !create(&d, 623, 495, 59, 19) ||
            !create(&d, 623, 95, 37, 11) || !create(&d, 951, 145, 18, 5))
            goto done;
        send_text(&d.p[3], "./maze\r");
        send_text(&d.p[2], "./chess\r");
        send_text(&d.p[1], "./mgreyes\r");
        send_text(&d.p[0], "./clock -s 07:30\r");
        motion(&d, 984, 208);
    } else if (demo) {
        const char *dir = SDL_GetBasePath();
        if (!dir || chdir(dir) || access("./test_rop", X_OK) || access("./hilbert", X_OK) ||
            access("./stringart", X_OK)) {
            fprintf(stderr, "Demo requires the original clients beside mgr.\n");
            goto done;
        }
        d.test = true; // known POSIX shell
        if (!create(&d, 30, 30, 52, 26) || !create(&d, 480, 30, 79, 26) ||
            !create(&d, 30, 485, 135, 23))
            goto done;
        send_text(&d.p[2], "./hilbert\r");
        send_text(&d.p[1], "./stringart\r");
        send_text(&d.p[0], "./test_rop\r");
    } else if (!create(&d, 432, 450, COLS, ROWS) || !create(&d, 44, 40, COLS, ROWS)) {
        perror("PTY");
        goto done;
    }
    if (!SDL_StartTextInput(w))
        goto done;
    if (record) {
        char path[1024];
        for (int i = 0; i < 32; i++) {
            Uint64 until = SDL_GetTicks() + 100;
            do {
                service(&d);
                SDL_Delay(2);
            } while (SDL_GetTicks() < until);
            if (snprintf(path, sizeof path, "%s/%04d.bmp", record, 82 + i) >= (int)sizeof path)
                goto done;
            d.snapshot = path;
            if (!draw(&d, r, tex))
                goto done;
        }
        status = 0;
        goto done;
    }
    if (test) {
        status = checks(&d, r, tex);
        goto done;
    }
    if (testing) {
        status = interactive_test(&d, r, tex, argc == 3 ? argv[2] : NULL);
        goto done;
    }
    if (preview) {
        Uint64 until = SDL_GetTicks() + 15000;
        unsigned seen = 0;
        while (SDL_GetTicks() < until) {
            for (int i = 0; i < 3; i++)
                pump(&d.p[i]);
            if (d.p[0].copies > seen) {
                seen = d.p[0].copies;
                if (seen < 7)
                    send_text(d.p, "\n");
            }
            if (seen == 7 && contains(d.p, "function 6:") && d.p[1].vectors >= 343 &&
                d.p[2].vectors >= 24000) {
                d.snapshot = argv[2];
                status = !draw(&d, r, tex);
                break;
            }
            SDL_Delay(5);
        }
        goto done;
    }
    SDL_HideCursor();
    float px, py;
    SDL_GetMouseState(&px, &py);
    SDL_RenderCoordinatesFromWindow(r, px, py, &px, &py);
    motion(&d, px, py);
    bool dirty = true;
    while (!d.quit) {
        SDL_Event e;
        if (SDL_WaitEventTimeout(&e, 12)) {
            do {
                SDL_ConvertEventToRenderCoordinates(r, &e);
                Menu before = d.menu;
                event(&d, &e);
                // Leave enough host travel for the final row at the bottom edge.
                if (d.menu && before != d.menu && d.y + ITEM_H * d.items >= HEIGHT) {
                    int x = d.mx + d.mw / 2, y = d.my + MB + ITEM_H / 2;
                    SDL_RenderCoordinatesToWindow(r, x, y, &px, &py);
                    SDL_WarpMouseInWindow(w, px, py);
                    d.x = d.anchor_x = x;
                    d.y = d.anchor_y = y;
                }
                dirty = true;
            } while (SDL_PollEvent(&e));
        }
        dirty |= service(&d);
        if (dirty && !draw(&d, r, tex))
            goto done;
        dirty = false;
    }
    status = 0;
done:
    if (status)
        fprintf(stderr, "MGR failed. SDL reported %s\n", SDL_GetError());
    for (int i = 0; i < d.count; i++)
        finish(&d.p[i]);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return status;
}
