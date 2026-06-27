#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <stdbool.h>

#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <wayland-client.h>

#include "shm.h"

struct state {
    struct wl_display *wl_display;
    struct wl_registry *wl_registry;
    struct wl_compositor *wl_compositor;
    struct wl_shm *wl_shm;
    struct wl_callback *wl_display_initial_callback;
    bool xrgb8888_supported;
};

static void handle_registry_global(void *data, struct wl_registry *registry,
    uint32_t name, const char *interface, [[maybe_unused]] uint32_t version)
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
        state->wl_shm = wl_shm;
    }
}

static void handle_registry_global_remove([[maybe_unused]] void *data, [[maybe_unused]] struct wl_registry *registry, uint32_t name)
{
    printf("[wl_registry.global_remove] name: %d\n", name);
}

static const struct wl_registry_listener wl_registry_listener = {
    .global = handle_registry_global,
    .global_remove = handle_registry_global_remove,
};

static void handle_shm_format(void *data, [[maybe_unused]] struct wl_shm *wl_shm, uint32_t format)
{
    struct state *state = data;
    bool xrgb8888 = false;
    fprintf(stderr, "wl_shm.format: format = %d\n", format);
    if (format == WL_SHM_FORMAT_XRGB8888) {
        fprintf(stderr, "wl_shm supports ARGB8888\n");
        xrgb8888 = true;
    }
    state->xrgb8888_supported = xrgb8888;
}

static const struct wl_shm_listener wl_shm_listener = {
    .format = handle_shm_format,
};

static void handle_wldisplay_init_callback(void *data,
    [[maybe_unused]] struct wl_callback *wl_callback,
    [[maybe_unused]] uint32_t cb_data)
{
    struct state *state = data;
    wl_shm_add_listener(state->wl_shm, &wl_shm_listener, state);
}

static const struct wl_callback_listener wldisplay_init_callback_listener = {
    .done = handle_wldisplay_init_callback,
};

static void setup_display_and_registry(struct state *state)
{
    state->wl_display = wl_display_connect(NULL);
    if (!state->wl_display) {
        fprintf(stderr, "failed to connect to wayland.\n");
        exit(1);
    }
    state->wl_registry = wl_display_get_registry(state->wl_display);
    if (!state->wl_registry) {
        fprintf(stderr, "failed to wl_display.get_registry\n");
        exit(2);
    }
}

static void bind_globals(struct state *state)
{
    struct wl_display* display = state->wl_display;
    struct wl_registry *registry = state->wl_registry;
    
    wl_registry_add_listener(registry, &wl_registry_listener, state);
    wl_display_roundtrip(display);
    state->wl_display_initial_callback = wl_display_sync(display);
    wl_callback_add_listener(state->wl_display_initial_callback, &wldisplay_init_callback_listener, state);
}

int main(void)
{
    struct state state = {};
    setup_display_and_registry(&state);
    bind_globals(&state);
    
    printf("Entering event loop...\n");
    while (wl_display_dispatch(state.wl_display) != -1) {
        // do nothing
    }
    
    return 0;
}
