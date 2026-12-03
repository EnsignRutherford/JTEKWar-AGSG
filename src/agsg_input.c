#include "build.h"
#include "baselayer.h"
#include "tekwar.h"
#include "agsg_input.h"

#ifdef JFTEKWAR_GAMESTATION_GO

#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define AGSG_EVENT_COUNT 32
#define AGSG_REL_Z 2
#define AGSG_REL_RX 3

static int agsg_keys_fd = -1;
static int agsg_trackball_fd = -1;
static int agsg_main_menu_visible;
static int agsg_home_exit;
static int agsg_exit_requested;
static int agsg_sdl_controller_seen;
static int agsg_dpad_left;
static int agsg_dpad_right;
static signed short agsg_key_to_button[KEY_MAX + 1];
static unsigned char agsg_button_scans[32];

static void agsg_handle_home(int pressed)
{
    if (pressed && (agsg_main_menu_visible || activemenu == 1)) {
        agsg_home_exit = 1;
        agsg_exit_requested = 1;
    }
    keystatus[1] = 0;
    keystatus[199] = 0;
}

static int agsg_read_text(const char *path, char *buffer, size_t size)
{
    FILE *file;
    size_t length;

    file = fopen(path, "r");
    if (!file) return 0;

    length = fread(buffer, 1, size - 1, file);
    fclose(file);
    buffer[length] = '\0';
    while (length > 0 && (buffer[length - 1] == '\n' || buffer[length - 1] == '\r' ||
                          buffer[length - 1] == ' ' || buffer[length - 1] == '\t')) {
        buffer[--length] = '\0';
    }
    return length != 0;
}

static int agsg_trackball_capable(int event)
{
    char path[96], bits[128], compact[128], *end;
    unsigned long long mask;
    size_t i, length = 0;

    Bsnprintf(path, sizeof(path), "/sys/class/input/event%d/device/capabilities/rel", event);
    if (!agsg_read_text(path, bits, sizeof(bits))) return 0;

    for (i = 0; bits[i] && length + 1 < sizeof(compact); ++i) {
        if (bits[i] != ' ' && bits[i] != '\t') compact[length++] = bits[i];
    }
    compact[length] = '\0';
    mask = strtoull(compact, &end, 16);
    return end != compact && (mask & (1ULL << AGSG_REL_Z)) && (mask & (1ULL << AGSG_REL_RX));
}

static void agsg_discard_pending_events(int fd)
{
    struct input_event events[16];

    while (read(fd, events, sizeof(events)) > 0) {
    }
}

static int agsg_find_trackball(void)
{
    int event;

    if (agsg_trackball_capable(5)) return 5;
    for (event = 0; event < AGSG_EVENT_COUNT; ++event) {
        if (event != 5 && agsg_trackball_capable(event)) return event;
    }
    return -1;
}

static int agsg_find_keys(void)
{
    char path[32], name[128];
    unsigned long keys[(KEY_MAX + (sizeof(unsigned long) * 8)) / (sizeof(unsigned long) * 8)];
    int fd, raw_button, word, bit;
    int event;

    for (event = 0; event < AGSG_EVENT_COUNT; ++event) {
        Bsnprintf(path, sizeof(path), "/dev/input/event%d", event);
        fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;

        memset(name, 0, sizeof(name));
        memset(keys, 0, sizeof(keys));
        if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) < 0 || strcmp(name, "agpio-keys") ||
            ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0) {
            close(fd);
            continue;
        }

        for (event = 0; event <= KEY_MAX; ++event) agsg_key_to_button[event] = -1;
        raw_button = 0;
        for (word = 0; word < (int)Barraylen(keys); ++word) {
            for (bit = 0; bit < (int)(sizeof(keys[0]) * 8); ++bit) {
                int key = word * (int)(sizeof(keys[0]) * 8) + bit;
                if (key <= KEY_MAX && (keys[word] & (1UL << bit))) {
                    agsg_key_to_button[key] = raw_button++;
                }
            }
        }
        agsg_discard_pending_events(fd);
        return fd;
    }
    return -1;
}

static int agsg_open_event(int event)
{
    char path[32];
    int fd;

    if (event < 0) return -1;
    Bsnprintf(path, sizeof(path), "/dev/input/event%d", event);
    fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd >= 0) agsg_discard_pending_events(fd);
    return fd;
}

static int agsg_scan_for_key(unsigned int code, int button)
{
    switch (button) {
    case 26: return 200;  /* D-pad up */
    case 29: return 208;  /* D-pad down */
    case 27: return 203;  /* D-pad left */
    case 28: return 205;  /* D-pad right */
    case 8:                /* Start opens gameplay menu and confirms menu choices. */
        return (agsg_main_menu_visible || activemenu) ? (activemenu == 4 ? 21 : 28) : 1;
    case 2:                /* A confirms menus and fires in gameplay. */
        return (agsg_main_menu_visible || activemenu) ? (activemenu == 4 ? 21 : 28) : keys[6];
    case 4:                /* B backs out of menus and uses in gameplay. */
        return (agsg_main_menu_visible || activemenu) ? (activemenu == 4 ? 49 : 1) : keys[7];
    case 1: return keys[7]; /* X uses/interacts. */
    case 5: return keys[4]; /* Y runs. */
    default: break;
    }

    switch (code) {
    case KEY_UP: return 200;
    case KEY_DOWN: return 208;
    case KEY_LEFT: return 203;
    case KEY_RIGHT: return 205;
    case KEY_ENTER:
    case BTN_START:
        return (agsg_main_menu_visible || activemenu) ? 28 : 1;
    case BTN_SOUTH:
        return (agsg_main_menu_visible || activemenu) ? 28 : keys[6];
    case BTN_EAST:
        return (agsg_main_menu_visible || activemenu) ? 1 : keys[7];
    case BTN_WEST:
        return keys[7];
    case BTN_NORTH:
        return keys[4];
    default: return -1;
    }
}

static void agsg_handle_key(unsigned int code, int value)
{
    int button, scan;

    if (code > KEY_MAX || value == 2) return;
    button = agsg_key_to_button[code];
    if (button < 0 || button >= (int)Barraylen(agsg_button_scans)) return;
    if (code == KEY_HOME || button == 25) {
        agsg_handle_home(value);
        return;
    }
    if (value) {
        scan = agsg_scan_for_key(code, button);
        if (getenv("TEKWAR_AGSG_INPUT_DEBUG")) {
            buildprintf("AGSG key code=%u button=%d scan=%d\n", code, button, scan);
        }
        agsg_button_scans[button] = scan >= 0 ? scan : 0;
        if (scan >= 0 && scan < 256) keystatus[scan] = 1;
    } else {
        scan = agsg_button_scans[button];
        if (scan > 0 && scan < 256) keystatus[scan] = 0;
        agsg_button_scans[button] = 0;
    }
    if (scan == 203) agsg_dpad_left = value != 0;
    if (scan == 205) agsg_dpad_right = value != 0;
}

void agsg_input_handle_sdl_button(int button, int pressed)
{
    int scan;

    agsg_sdl_controller_seen = 1;
    if (button == 17) { /* SDL_CONTROLLER_BUTTON_MISC1, mapped from agpio Home. */
        agsg_handle_home(pressed);
        return;
    }
    switch (button) {
    case 11: scan = 200; break; /* SDL_CONTROLLER_BUTTON_DPAD_UP */
    case 12: scan = 208; break; /* SDL_CONTROLLER_BUTTON_DPAD_DOWN */
    case 13: scan = 203; break; /* SDL_CONTROLLER_BUTTON_DPAD_LEFT */
    case 14: scan = 205; break; /* SDL_CONTROLLER_BUTTON_DPAD_RIGHT */
    case 6:  scan = (agsg_main_menu_visible || activemenu) ? (activemenu == 4 ? 21 : 28) : 1; break;
    case 0:  scan = (agsg_main_menu_visible || activemenu) ? (activemenu == 4 ? 21 : 28) : keys[6]; break;
    case 1:  scan = (agsg_main_menu_visible || activemenu) ? (activemenu == 4 ? 49 : 1) : keys[7]; break;
    case 2:  scan = keys[7]; break;
    case 3:  scan = keys[4]; break;
    default: return;
    }

    if (scan >= 0 && scan < 256) keystatus[scan] = pressed != 0;
    if (scan == 203) agsg_dpad_left = pressed != 0;
    if (scan == 205) agsg_dpad_right = pressed != 0;
}

static void agsg_pump_fd(int fd, int keys_device)
{
    struct input_event events[16];
    ssize_t length;
    int i, count;

    if (fd < 0) return;
    while ((length = read(fd, events, sizeof(events))) > 0) {
        count = length / (int)sizeof(events[0]);
        for (i = 0; i < count; ++i) {
            if (keys_device && events[i].type == EV_KEY) {
                agsg_handle_key(events[i].code, events[i].value);
            } else if (!keys_device && events[i].type == EV_REL) {
                if (events[i].code == AGSG_REL_Z) mousex += events[i].value;
                else if (events[i].code == AGSG_REL_RX) mousey += events[i].value;
            }
        }
    }
}

static void agsg_pump_home_fd(int fd)
{
    struct input_event events[16];
    ssize_t length;
    int i, count;

    if (fd < 0) return;
    while ((length = read(fd, events, sizeof(events))) > 0) {
        count = length / (int)sizeof(events[0]);
        for (i = 0; i < count; ++i) {
            if (events[i].type == EV_KEY && events[i].code <= KEY_MAX &&
                (events[i].code == KEY_HOME || agsg_key_to_button[events[i].code] == 25)) {
                agsg_handle_home(events[i].value);
            }
        }
    }
}

int agsg_input_init(void)
{
    int event;

    event = agsg_find_trackball();
    agsg_trackball_fd = agsg_open_event(event);
    agsg_keys_fd = agsg_find_keys();
    return 0;
}

void agsg_input_uninit(void)
{
    if (agsg_keys_fd >= 0) close(agsg_keys_fd);
    if (agsg_trackball_fd >= 0) close(agsg_trackball_fd);
    agsg_keys_fd = agsg_trackball_fd = -1;
    agsg_sdl_controller_seen = 0;
    agsg_exit_requested = 0;
    agsg_dpad_left = agsg_dpad_right = 0;
    memset(agsg_key_to_button, 0xff, sizeof(agsg_key_to_button));
    memset(agsg_button_scans, 0, sizeof(agsg_button_scans));
}

void agsg_input_pump(void)
{
    if (agsg_keys_fd < 0) agsg_keys_fd = agsg_find_keys();
    if (agsg_trackball_fd < 0) agsg_trackball_fd = agsg_open_event(agsg_find_trackball());
    if (agsg_sdl_controller_seen) agsg_pump_home_fd(agsg_keys_fd);
    else agsg_pump_fd(agsg_keys_fd, 1);
    agsg_pump_fd(agsg_trackball_fd, 0);
}

void agsg_input_set_main_menu_visible(int visible)
{
    agsg_main_menu_visible = visible != 0;
    if (agsg_main_menu_visible) agsg_home_exit = 0;
}

int agsg_input_home_exit_requested(void)
{
    return agsg_home_exit;
}

int agsg_input_take_home_exit(void)
{
    int requested = agsg_home_exit;
    agsg_home_exit = 0;
    return requested;
}

int agsg_input_exit_requested(void)
{
    return agsg_exit_requested;
}

int agsg_input_dpad_turn_direction(void)
{
    return agsg_dpad_right - agsg_dpad_left;
}

#else

int agsg_input_init(void) { return 0; }
void agsg_input_uninit(void) {}
void agsg_input_pump(void) {}
void agsg_input_handle_sdl_button(int button, int pressed) { (void)button; (void)pressed; }
void agsg_input_set_main_menu_visible(int visible) { (void)visible; }
int agsg_input_home_exit_requested(void) { return 0; }
int agsg_input_take_home_exit(void) { return 0; }
int agsg_input_exit_requested(void) { return 0; }
int agsg_input_dpad_turn_direction(void) { return 0; }

#endif
