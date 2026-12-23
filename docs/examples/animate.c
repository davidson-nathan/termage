#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include "termage.h"

static uint64_t clock_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

static void wait_until(uint64_t deadline)
{
    uint64_t now = clock_ms();
    if (deadline > now)
    {
        uint64_t ms = deadline - now;
        struct timespec delay = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000};
        nanosleep(&delay, NULL);
    }
}

int main(void)
{
    enum { W = 64, H = 32 };
    uint8_t pixels[W * H * 4];
    termage_context *ctx = NULL;
    termage_animation *anim = NULL;
    termage_config cfg = {.write_fd = STDOUT_FILENO};
    termage_origin origin = {.col = 0, .row = 0, .preserve_cursor = 1};
    termage_placement box = {.cols = 32, .rows = 12, .preserve_aspect = 1};
    termage_status st = termage_context_create(&ctx, &cfg);
    uint64_t next = 0, end;

    if (st == TERMAGE_STATUS_OK)
        st = termage_detect(ctx, STDOUT_FILENO);
    if (st == TERMAGE_STATUS_OK)
        st = termage_set_origin(ctx, &origin);
    if (st == TERMAGE_STATUS_OK)
        st = termage_animation_create(ctx, &anim);

    for (int f = 0; f < 16 && st == TERMAGE_STATUS_OK; ++f)
    {
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                int i = (y * W + x) * 4;
                int distance = x - f * 4;
                pixels[i] = distance >= 0 && distance < 8 ? 255 : 15;
                pixels[i + 1] = distance >= 0 && distance < 8 ? 160 : 35;
                pixels[i + 2] = 70;
                pixels[i + 3] = 255;
            }
        st = termage_animation_feed_frame(anim, pixels, W, H, W * 4, 80);
    }
    if (st == TERMAGE_STATUS_OK)
        st = termage_animation_set_loop(anim, 0);

    end = clock_ms() + 3000;
    if (st == TERMAGE_STATUS_OK)
        st = termage_animation_play(anim, &box, clock_ms(), &next);
    if (st == TERMAGE_STATUS_OK)
        st = termage_flush(ctx);
    while (st == TERMAGE_STATUS_OK && clock_ms() < end)
    {
        wait_until(next && next < end ? next : end);
        if (clock_ms() >= end || !next)
            break;
        st = termage_animation_tick(anim, clock_ms(), &next);
        if (st == TERMAGE_STATUS_OK)
            st = termage_flush(ctx);
    }
    if (anim)
    {
        termage_status stop = termage_animation_stop(anim);
        if (st == TERMAGE_STATUS_OK)
            st = stop;
        termage_animation_destroy(anim);
    }
    if (ctx)
    {
        termage_status flush = termage_flush(ctx);
        if (st == TERMAGE_STATUS_OK)
            st = flush;
        termage_context_destroy(ctx);
    }
    if (st != TERMAGE_STATUS_OK)
        fprintf(stderr, "termage: %s\n", termage_status_string(st));
    return st == TERMAGE_STATUS_OK ? 0 : 1;
}
