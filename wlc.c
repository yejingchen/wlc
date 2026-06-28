#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <stdbool.h>
#include <sys/mman.h>

#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "xdg-decoration-unstable-v1-client-protocol.h"

#include "shm.h"

constexpr static int WIDTH = 200;
constexpr static int HEIGHT = 200;
constexpr static int BYTES_PER_PIXEL = 4;
constexpr static int STRIDE = WIDTH * BYTES_PER_PIXEL;
constexpr static int SHM_POOL_SIZE = HEIGHT * STRIDE * 2; // double buffering

struct state {
    struct wl_display *wl_display;
    struct wl_registry *wl_registry;
    struct wl_compositor *wl_compositor;
    struct wl_shm *wl_shm;
    bool xrgb8888_supported;

    struct wl_shm_pool *wl_shm_pool; // for our single surface
    int shm_pool_fd;
    void *shm_pool_data;
    struct wl_buffer *wl_buffers[2];
    uint32_t *buf_data[2];

    struct wl_surface *wl_surface;
    struct xdg_wm_base *xdg_wm_base;
    struct xdg_surface *xdg_surface;
    struct xdg_toplevel *xdg_toplevel;
    struct zxdg_decoration_manager_v1 *zxdg_decoration_manager_v1;
    struct zxdg_toplevel_decoration_v1 *zxdg_toplevel_decoration_v1;

    bool cleanup_done;
};

static void state_destroy(struct state *state)
{
    zxdg_toplevel_decoration_v1_destroy(state->zxdg_toplevel_decoration_v1);
    state->zxdg_toplevel_decoration_v1 = nullptr;

    xdg_toplevel_destroy(state->xdg_toplevel);
    state->xdg_toplevel = nullptr;

    xdg_surface_destroy(state->xdg_surface);
    state->xdg_surface = nullptr;

    xdg_wm_base_destroy(state->xdg_wm_base);
    state->xdg_wm_base = nullptr;

    wl_surface_destroy(state->wl_surface);
    state->wl_surface = nullptr;

    state->wl_buffers[0] = nullptr;

    wl_shm_pool_destroy(state->wl_shm_pool);
    state->wl_shm_pool = nullptr;

    munmap(state->shm_pool_data, SHM_POOL_SIZE);
    close(state->shm_pool_fd);
    state->shm_pool_fd = -1;
}

static void handle_shm_format(void *data, [[maybe_unused]] struct wl_shm *wl_shm, uint32_t format)
{
    struct state *state = data;
    if (format == WL_SHM_FORMAT_XRGB8888) {
        fprintf(stderr, "wl_shm supports XRGB8888\n");
        state->xrgb8888_supported = true;
    }
}

static const struct wl_shm_listener wl_shm_listener = {
    .format = handle_shm_format,
};

void handle_xdg_wm_base_ping([[maybe_unused]] void *data,
                             struct xdg_wm_base *xdg_wm_base, uint32_t serial)
{
    xdg_wm_base_pong(xdg_wm_base, serial);
}


static const struct xdg_wm_base_listener xdg_wm_base_listener = {
    .ping = handle_xdg_wm_base_ping,
};

static void handle_registry_global(void *data, struct wl_registry *registry,
                                   uint32_t name, const char *interface, [[maybe_unused]] uint32_t version)
{
    struct state *state = data;
    if (!strcmp(interface, wl_compositor_interface.name)) {
        fprintf(stderr, "Binding to %d (%s version %d)...\n", name, interface, 6);
        struct wl_compositor *compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 6);
        if (!compositor) {
            fprintf(stderr, "failed!\n");
            exit(3);
        }
        state->wl_compositor = compositor;
    } else if (!strcmp(interface, wl_shm_interface.name)) {
        fprintf(stderr, "Binding to %d (%s version %d)...\n", name, interface, 2);
        struct wl_shm *wl_shm = wl_registry_bind(registry, name, &wl_shm_interface, 2);
        if (!wl_shm) {
            fprintf(stderr, "failed!\n");
            exit(4);
        }
        state->wl_shm = wl_shm;
        wl_shm_add_listener(state->wl_shm, &wl_shm_listener, state);
    } else if (!strcmp(interface, xdg_wm_base_interface.name)) {
        fprintf(stderr, "Binding to %d (%s version %d)...\n", name, interface, 6);
        struct xdg_wm_base *xdg_wm_base = wl_registry_bind(registry, name, &xdg_wm_base_interface, 6);
        if (!xdg_wm_base) {
            fprintf(stderr, "failed!\n");
            exit(9);
        }
        state->xdg_wm_base = xdg_wm_base;
        xdg_wm_base_add_listener(xdg_wm_base, &xdg_wm_base_listener, state);
    } else if (!strcmp(interface, zxdg_decoration_manager_v1_interface.name)) {
        fprintf(stderr, "Binding to %d (%s version %d)...\n", name, interface, 2);
        struct zxdg_decoration_manager_v1 *zxdg_decoration_manager_v1 = wl_registry_bind(registry, name, &zxdg_decoration_manager_v1_interface, 2);
        if (!zxdg_decoration_manager_v1) {
            fprintf(stderr, "failed!\n");
            exit(12);
        }
        state->zxdg_decoration_manager_v1 = zxdg_decoration_manager_v1;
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
    struct wl_display *display = state->wl_display;
    struct wl_registry *registry = state->wl_registry;
    
    wl_registry_add_listener(registry, &wl_registry_listener, state);
    wl_display_roundtrip(display);
}

static void setup_shm_pool(struct wl_shm *wl_shm, struct state *state)
{
    int fd = allocate_shm_file(SHM_POOL_SIZE);
    void *pool_data = mmap(NULL, SHM_POOL_SIZE, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0);
    if (pool_data == MAP_FAILED) {
        fprintf(stderr, "failed to mmap when creating wl_shm_pool: %s\n", strerror(errno));
        exit(5);
    }
    struct wl_shm_pool *pool = wl_shm_create_pool(wl_shm, fd, SHM_POOL_SIZE);
    if (!pool) {
        fprintf(stderr, "failed to create wl_shm_pool!\n");
        exit(6);
    }

    state->wl_shm_pool = pool;
    state->shm_pool_data = pool_data;
    state->shm_pool_fd = fd;

    // wl_shm is not needed anymore, destroy it.
    // existing wl_shm_pool won't be affected.
    wl_shm_release(wl_shm);
    state->wl_shm = nullptr;
}

void handle_wl_buffer_release([[maybe_unused]] void *data, struct wl_buffer *wl_buffer)
{
    wl_buffer_destroy(wl_buffer);
}

const struct wl_buffer_listener wl_buffer_listener = {
    .release = handle_wl_buffer_release,
};

static void create_wl_buffer(struct wl_shm_pool *wl_shm_pool, struct state *state)
{
    int index = 0;
    int offset = STRIDE * HEIGHT * index;
    struct wl_buffer *buffer = wl_shm_pool_create_buffer(wl_shm_pool, offset, WIDTH, HEIGHT, STRIDE, WL_SHM_FORMAT_XRGB8888);
    if (!buffer) {
        fprintf(stderr, "failed to create wl_buffer!\n");
        exit(7);
    }
    wl_buffer_add_listener(buffer, &wl_buffer_listener, state);
    state->wl_buffers[0] = buffer;
    state->buf_data[0] = (uint32_t *) (uint8_t *)state->shm_pool_data + offset;
}

static void draw_buffer(uint32_t buf[WIDTH * HEIGHT], uint32_t color)
{
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < HEIGHT; x++)
            buf[y * WIDTH + x] = color;
}

static struct wl_surface *make_surface(struct wl_compositor *wl_compositor)
{
    struct wl_surface *surface = wl_compositor_create_surface(wl_compositor);
    if (!surface) {
        fprintf(stderr, "failed to create wl_surface!\n");
        exit(8);
    }
    return surface;
}

static void handle_xdg_surface_configure(void *data, struct xdg_surface *xdg_surface, uint32_t serial)
{
    struct state *state = data;
    xdg_surface_ack_configure(xdg_surface, serial);

    struct wl_surface *wl_surface = state->wl_surface;
    wl_surface_attach(wl_surface, state->wl_buffers[0], 0, 0);
    //wl_surface_damage(wl_surface, 0, 0, WIDTH, HEIGHT);
    wl_surface_commit(wl_surface);
    fprintf(stderr, "wl_surface commited!\n");

}

const struct xdg_surface_listener xdg_surface_listener = {
    .configure = handle_xdg_surface_configure,
};

static void handle_xdg_toplevel_close(void *data, [[maybe_unused]] struct xdg_toplevel *xdg_toplevel)
{
    struct state *state = data;
    state_destroy(state);
    state->cleanup_done = true;
}

static void handle_xdg_toplevel_wm_capabilities([[maybe_unused]] void *data,
                                                [[maybe_unused]] struct xdg_toplevel *xdg_toplevel,
                                                [[maybe_unused]] struct wl_array *capabilities)
{
    // do nothing
}

void handle_xdg_toplevel_configure_bounds([[maybe_unused]] void *data,
                                          [[maybe_unused]] struct xdg_toplevel *xdg_toplevel,
                                          [[maybe_unused]] int32_t width,
                                          [[maybe_unused]] int32_t height)
{
    // nothing
}

void handle_xdg_toplevel_configure([[maybe_unused]] void *data,
                                   [[maybe_unused]] struct xdg_toplevel *xdg_toplevel,
                                   [[maybe_unused]] int32_t width,
                                   [[maybe_unused]] int32_t height,
                                   [[maybe_unused]] struct wl_array *states)
{
    // nothing
}

const struct xdg_toplevel_listener xdg_toplevel_listener = {
    .configure = handle_xdg_toplevel_configure,
    .close = handle_xdg_toplevel_close,
    .configure_bounds = handle_xdg_toplevel_configure_bounds,
    .wm_capabilities = handle_xdg_toplevel_wm_capabilities,
};

static void make_xdg_surface(struct xdg_wm_base *xdg_wm_base, struct wl_surface *wl_surface,
                             struct state *state)
{
    struct xdg_surface *xdg_surface = xdg_wm_base_get_xdg_surface(xdg_wm_base, wl_surface);
    if (!xdg_surface) {
        fprintf(stderr, "Failed to create xdg_surface!\n");
        exit(10);
    }
    state->xdg_surface = xdg_surface;
    xdg_surface_add_listener(xdg_surface, &xdg_surface_listener, state);

    struct xdg_toplevel *xdg_toplevel = xdg_surface_get_toplevel(xdg_surface);
    if (!xdg_toplevel) {
        fprintf(stderr, "Failed to create xdg_toplevel!\n");
        exit(11);
    }
    state->xdg_toplevel = xdg_toplevel;
    xdg_toplevel_add_listener(xdg_toplevel, &xdg_toplevel_listener, state);
    xdg_toplevel_set_title(xdg_toplevel, "Example Wayland Client");
    xdg_toplevel_set_app_id(xdg_toplevel, "com.github.yejingchen.wlc");
    xdg_toplevel_set_min_size(xdg_toplevel, 200, 200);
    xdg_toplevel_set_max_size(xdg_toplevel, 200, 200);
}

void handle_zxdg_toplevel_decoration_configure([[maybe_unused]] void *data,
                  struct zxdg_toplevel_decoration_v1 *zxdg_toplevel_decoration_v1,
                  uint32_t mode)
{
    fprintf(stderr, "zxdg_toplevel_decoration_v1.configure(mode:%d)\n", mode);
    zxdg_toplevel_decoration_v1_set_mode(zxdg_toplevel_decoration_v1, mode);
}

static const struct zxdg_toplevel_decoration_v1_listener zxdg_toplevel_decoration_v1_listener = {
    .configure = handle_zxdg_toplevel_decoration_configure,
};

static void add_xdg_decoration(struct xdg_toplevel *xdg_toplevel, struct state *state)
{
    struct zxdg_decoration_manager_v1 *zxdg_decoration_manager_v1 = state->zxdg_decoration_manager_v1;
    struct zxdg_toplevel_decoration_v1 *zxdg_toplevel_decoration_v1 = zxdg_decoration_manager_v1_get_toplevel_decoration(zxdg_decoration_manager_v1, xdg_toplevel);
    if (!zxdg_toplevel_decoration_v1) {
        fprintf(stderr, "Failed to create zxdg_toplevel_decoration_v1 for xdg_toplevel!\n");
        exit(13);
    }
    state->zxdg_toplevel_decoration_v1 = zxdg_toplevel_decoration_v1;
    zxdg_toplevel_decoration_v1_add_listener(zxdg_toplevel_decoration_v1, &zxdg_toplevel_decoration_v1_listener, state);
    zxdg_toplevel_decoration_v1_set_mode(zxdg_toplevel_decoration_v1, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
}

int main(void)
{
    struct state state = {};
    state.shm_pool_fd = -1;
    setup_display_and_registry(&state);
    bind_globals(&state);
    wl_display_dispatch(state.wl_display);

    setup_shm_pool(state.wl_shm, &state);
    create_wl_buffer(state.wl_shm_pool, &state);
    draw_buffer(state.buf_data[0], 0xFFAAAA88);
    state.wl_surface = make_surface(state.wl_compositor);
    make_xdg_surface(state.xdg_wm_base, state.wl_surface, &state);
    add_xdg_decoration(state.xdg_toplevel, &state);
    wl_surface_commit(state.wl_surface);
    
    printf("Entering event loop...\n");
    while (wl_display_dispatch(state.wl_display)) {
        if (state.cleanup_done)
            break;
    }

    wl_display_dispatch(state.wl_display);
    wl_registry_destroy(state.wl_registry);
    wl_display_disconnect(state.wl_display);
    
    return 0;
}
