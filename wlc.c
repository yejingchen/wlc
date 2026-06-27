#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <wayland-client.h>

#include "shm.h"

#define PROJECT_NAME "wlc"

struct state {
    struct wl_compositor *wl_compositor;
    struct wl_shm *wl_shm;
};

static void handle_registry_global(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    struct state *state = data;
    if (!strcmp(interface, wl_compositor_interface.name)) {
        fprintf(stderr, "Binding to %d (%s version %d)...\n", name, wl_compositor_interface.name, 6);
        struct wl_compositor *compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 6);
        if (!compositor) {
            fprintf(stderr, "failed!\n");
            exit(3);
        }
        state->wl_compositor = compositor;
    } else if (!strcmp(interface, wl_shm_interface.name)) {
        fprintf(stderr, "Binding to %d (%s version %d)...\n", name, wl_shm_interface.name, 2);
        struct wl_shm *wl_shm = wl_registry_bind(registry, name, &wl_shm_interface, 2);
        if (!wl_shm) {
            fprintf(stderr, "failed!\n");
            exit(4);
        }
    }
}

static void handle_registry_global_remove(void *data, struct wl_registry *registry, uint32_t name)
{
    printf("[wl_registry.global_remove] name: %d\n", name);
}

static const struct wl_registry_listener registry_listener = {
    .global = handle_registry_global,
    .global_remove = handle_registry_global_remove,
};

static void bind_globals(struct wl_display* display, struct wl_registry *registry, struct state *state)
{
    wl_registry_add_listener(registry, &registry_listener, state);
    wl_display_roundtrip(display);
}

int main(void)
{
    struct state state = {};
    struct wl_display *display = wl_display_connect(NULL);
    if (!display) {
        fprintf(stderr, "failed to connect to wayland.\n");
        return 1;
    }
    struct wl_registry *registry = wl_display_get_registry(display);
    if (!registry) {
        fprintf(stderr, "failed to wl_display.get_registry\n");
        return 2;
    }
    bind_globals(display, registry, &state);
    printf("This is project %s.\n", PROJECT_NAME);
    return 0;
}
