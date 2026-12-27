#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "twinkle/twinkle.h"

static void test_pacing(void) {
    const uint64_t start = 1000000000ULL;
    uint64_t due = twinkle_next_deadline(0, start);
    assert(due == start + TWINKLE_TICK_NS / 2);

    TwinkleAudio *audio = twinkle_audio_create(NULL);
    assert(audio != NULL);
    float stereo[2 * TWINKLE_AUDIO_MAX_FRAMES];
    uint64_t samples = 0;
    for (int i = 0; i < 6000; i++) {
        uint64_t ready = (i % 2) ? (due + 1000000ULL) : (due - 5000000ULL);
        due = twinkle_next_deadline(due, ready);
        samples += (uint64_t)twinkle_audio_tick(audio, NULL, 0, stereo);
    }
    uint64_t elapsed = due - start - TWINKLE_TICK_NS / 2;
    assert(elapsed > 100290000000ULL && elapsed < 100291000000ULL);
    uint64_t expected = elapsed * TWINKLE_AUDIO_RATE / 1000000000ULL;
    assert(samples + 1 >= expected && samples <= expected + 1);
    uint64_t stalled = due + 5 * TWINKLE_TICK_NS;
    assert(twinkle_next_deadline(due, stalled) == stalled + TWINKLE_TICK_NS / 2);
    twinkle_audio_destroy(audio);
    printf("test_pacing: ok\n");
}

static void test_audio_loop_dedup_and_stereo(void) {
    TwinkleAudio *audio = twinkle_audio_create(NULL);
    assert(audio != NULL);
    assert(twinkle_audio_init_synth(audio));

    /* Non-looping synth one-shots should stack polyphonically. */
    float stereo[2 * TWINKLE_AUDIO_MAX_FRAMES];
    uint16_t sfx[2] = { 1, 1 };
    int n = twinkle_audio_tick(audio, sfx, 2, stereo);
    assert(n > 700);
    assert(twinkle_audio_active_voices(audio) == 2);
    twinkle_audio_trigger(audio, 2);
    twinkle_audio_stop_sample(audio, TWINKLE_AUDIO_SYNTH_SAMPLES + 1);
    assert(twinkle_audio_active_voices(audio) == 1);
    twinkle_audio_command(audio, 0x52);
    assert(twinkle_audio_active_voices(audio) == 0);

    /* Interleaved stereo looping BGM samples must deduplicate on re-trigger. */
    int16_t bgm_pcm[2 * 1024];
    for (int i = 0; i < 1024; i++) {
        bgm_pcm[2 * i] = 16384;      /* Left  = +0.25 */
        bgm_pcm[2 * i + 1] = -8192;  /* Right = -0.125 */
    }
    assert(twinkle_audio_set_sample(audio, 7, bgm_pcm, 1024, 1024, TWINKLE_AUDIO_RATE, 64, 1));
    uint16_t bgm[1] = { 7 };
    twinkle_audio_tick(audio, bgm, 1, stereo);
    assert(twinkle_audio_active_voices(audio) == 1);
    assert(fabsf(stereo[0] - 0.25f) < 1e-4f);
    assert(fabsf(stereo[1] + 0.125f) < 1e-4f);

    /* Re-triggering sample 7 must keep 1 voice (not double amplitude to 0.5). */
    twinkle_audio_tick(audio, bgm, 1, stereo);
    assert(twinkle_audio_active_voices(audio) == 1);
    assert(fabsf(stereo[0] - 0.25f) < 1e-4f);

    assert(twinkle_audio_set_sample(audio, 8, bgm_pcm, 1024, 0, TWINKLE_AUDIO_RATE, 64, 1));
    twinkle_audio_trigger(audio, 8);
    twinkle_audio_stop_sample(audio, 0);
    twinkle_audio_stop_sample(audio, TWINKLE_AUDIO_MAX_SAMPLES);
    assert(twinkle_audio_active_voices(audio) == 2);
    twinkle_audio_stop_sample(audio, 7);
    assert(twinkle_audio_active_voices(audio) == 1);
    twinkle_audio_tick(audio, NULL, 0, stereo);
    assert(fabsf(stereo[0] - 0.25f) < 1e-4f);
    twinkle_audio_tick(audio, NULL, 0, stereo);
    assert(twinkle_audio_active_voices(audio) == 0);
    twinkle_audio_trigger(audio, 7);
    assert(twinkle_audio_active_voices(audio) == 1);

    /* IO command 0x08 resets to system/synth bank and silences voices. */
    twinkle_audio_command(audio, 0x08);
    assert(twinkle_audio_active_voices(audio) == 0);
    assert(twinkle_audio_is_system_bank(audio));

    twinkle_audio_destroy(audio);
    printf("test_audio_loop_dedup_and_stereo: ok\n");
}

static void test_io_marquee_and_backup(void) {
    TwinkleIoState io;
    twinkle_io_reset(&io);
    assert(strcmp(io.marqueeColumns, "         ") == 0);

    const char *msg = "3RD STYLE";
    for (int i = 0; i < TWINKLE_MARQUEE_COLUMNS; i++) {
        uint16_t pkt = (uint16_t)(0x1000u | ((unsigned)i << 8) | (unsigned char)msg[i]);
        assert(twinkle_io_panel_command(&io, pkt) == 1);
    }
    assert(strcmp(io.marqueeColumns, "3RD STYLE") == 0);
    assert(twinkle_io_panel_command(&io, 0x0013u) == 0);

    twinkle_io_update_input(&io, TWINKLE_START_1P | TWINKLE_VEFX, 3, -2);
    assert(io.edge_keys == (TWINKLE_START_1P | TWINKLE_VEFX));
    assert(io.turntable_pos[0] == 3);
    assert(io.turntable_pos[1] == 254);

    twinkle_io_update_input(&io, TWINKLE_START_1P | TWINKLE_VEFX, 0, 0);
    assert(io.edge_keys == 0);
    assert(io.held_keys == (TWINKLE_START_1P | TWINKLE_VEFX));

    const char *path = "build/test_backup.bin";
    uint32_t save_data[4] = { 0x11223344u, 0x55667788u, 0x99aabbccu, 0xddeeff00u };
    uint32_t load_data[4] = { 0 };
    int loaded = 0;
    assert(twinkle_backup_save(path, save_data, sizeof(save_data)) == 1);
    assert(twinkle_backup_load(path, load_data, sizeof(load_data), &loaded) == 1);
    assert(loaded == 1);
    assert(memcmp(save_data, load_data, sizeof(save_data)) == 0);
    remove(path);

    loaded = 1;
    assert(twinkle_backup_load("build/nonexistent_backup.bin", load_data, sizeof(load_data), &loaded) == 1);
    assert(loaded == 0);
    printf("test_io_marquee_and_backup: ok\n");
}

static void test_gpu_prims_and_bmp(void) {
    TwinkleGpu *gpu = twinkle_gpu_create();
    assert(gpu != NULL);
    static uint32_t pixels[TWINKLE_SCREEN_W * TWINKLE_SCREEN_H];

    twinkle_gpu_begin_frame(gpu);
    /* Priority 20 (behind) draws red, priority 10 (front) draws green. */
    twinkle_gpu_queue_rect(gpu, 20, 10, 10, 20, 20, 255, 0, 0, 255);
    twinkle_gpu_queue_rect(gpu, 10, 15, 15, 10, 10, 0, 255, 0, 255);
    /* Equal-priority PSX OT LIFO: second insert at priority 10 draws BEFORE first,
     * so the earlier insert (green) remains on top where they overlap. */
    twinkle_gpu_queue_rect(gpu, 10, 15, 15, 10, 10, 0, 0, 255, 255);
    twinkle_gpu_queue_line(gpu, 5, 0, 0, 31, 0, 0, 0, 255);
    assert(twinkle_gpu_prim_count(gpu) == 4);

    twinkle_gpu_render(gpu, pixels, 1);
    assert(pixels[12 * TWINKLE_SCREEN_W + 12] == 0xffff0000u);
    assert(pixels[18 * TWINKLE_SCREEN_W + 18] == 0xff00ff00u);
    assert(pixels[0 * TWINKLE_SCREEN_W + 10] == 0xff0000ffu);

    /* Test MGP palette + 4bpp texture archive parsing, CLUT strip upload, and STP blend. */
    static uint8_t col_mgp[8224 + 16];
    static uint8_t tex_mgp[8224 + 16];
    memset(col_mgp, 0, sizeof(col_mgp));
    memset(tex_mgp, 0, sizeof(tex_mgp));
    memcpy(col_mgp, "MG\0\1", 4);
    uint32_t len = 8224u, id = 5u, hdr_sz = 32u, dim = 0x00800080u;
    memcpy(col_mgp + 4, &len, 4);
    memcpy(col_mgp + 12, &id, 4);
    col_mgp[18] = 2;
    memcpy(col_mgp + 20, &hdr_sz, 4);
    /* Color 1 = pure red (0x001f), Color 2 = pure green w/ STP (0x83e0). */
    col_mgp[32 + 2] = 0x1f; col_mgp[32 + 3] = 0x00;
    col_mgp[32 + 4] = 0xe0; col_mgp[32 + 5] = 0x83;
    memcpy(col_mgp + 8224, "_DATAEND_MGPACK_", 16);

    memcpy(tex_mgp, "MG\0\1", 4);
    id = 10u;
    memcpy(tex_mgp + 4, &len, 4);
    memcpy(tex_mgp + 12, &id, 4);
    tex_mgp[18] = 0; /* 4bpp packed */
    memcpy(tex_mgp + 20, &hdr_sz, 4);
    memcpy(tex_mgp + 24, &dim, 4);
    memset(tex_mgp + 32, 0x21, 8192); /* alternating index 1 (red) and 2 (STP green) */
    memcpy(tex_mgp + 8224, "_DATAEND_MGPACK_", 16);

    assert(twinkle_gpu_parse_mgp(gpu, col_mgp, sizeof(col_mgp), 1) == 1);
    assert(twinkle_gpu_parse_mgp(gpu, tex_mgp, sizeof(tex_mgp), 0) == 1);
    assert(twinkle_gpu_page_loaded(gpu, 10, 5) == 1);

    twinkle_gpu_begin_frame(gpu);
    twinkle_gpu_queue_rect(gpu, 20, 0, 0, 16, 16, 0, 0, 255, 255); /* blue bg */
    /* ABR 1 (additive) on STP pixel: blue (0,0,255) + green (0,255,0) = cyan (0,255,255). */
    twinkle_gpu_queue_sprite(gpu, 10, 0, 0, 8, 8, 10, 0, 0, 5, 0,
                           (1u << 30) | (1u << 28), 128, 128, 128, 4096, 4096);
    twinkle_gpu_render(gpu, pixels, 1);
    assert(pixels[0] == 0xffff0000u); /* index 1: opaque red */
    assert(pixels[1] == 0xff00ffffu); /* index 2: STP additive green over blue = cyan */

    /* CLUT strip upload updates palette entry 1 from red to white (0x7fff). */
    uint16_t white = 0x7fffu;
    assert(twinkle_gpu_upload_clut_strip(gpu, 5, 1, 1, &white) == 1);
    twinkle_gpu_render(gpu, pixels, 1);
    assert(pixels[0] == 0xffffffffu);

    const char *bmp = "build/test_frame.bmp";
    assert(twinkle_gpu_save_bmp(bmp, pixels) == 1);
    FILE *f = fopen(bmp, "rb");
    assert(f != NULL);
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fclose(f);
    assert(sz == 54 + TWINKLE_SCREEN_W * TWINKLE_SCREEN_H * 3);
    remove(bmp);

    twinkle_gpu_destroy(gpu);
    printf("test_gpu_prims_and_bmp: ok\n");
}

static void test_dvd_sync_state_machine(void) {
    TwinkleDvd dvd;
    unsigned prog = 99;
    int age = 99;

    twinkle_dvd_reset(&dvd);
    assert(twinkle_dvd_frame(&dvd, 0, &prog, &age) == 0);
    assert(prog == 0 && age == 0);

    /* Stage Gameplay Single Play: seek(7) -> play(100) -> hidden during 112-frame fade -> reveal at 212. */
    twinkle_dvd_seek(&dvd, 7);
    assert(twinkle_dvd_frame(&dvd, 100, &prog, &age) == 0);
    twinkle_dvd_play(&dvd, 100);
    assert(twinkle_dvd_frame(&dvd, 150, &prog, &age) == 0); /* overlay still off */
    twinkle_dvd_set_visible(&dvd, 1, 212);
    assert(twinkle_dvd_frame(&dvd, 213, &prog, &age) == 1);
    assert(prog == 7 && age == 112);

    /* Double Play reveal (+64 ticks later): playback clock was not reset by overlay switch. */
    twinkle_dvd_set_visible(&dvd, 0, 213);
    assert(twinkle_dvd_frame(&dvd, 250, &prog, &age) == 0);
    twinkle_dvd_set_visible(&dvd, 1, 276);
    assert(twinkle_dvd_frame(&dvd, 277, &prog, &age) == 1);
    assert(prog == 7 && age == 176);

    /* Stop clears program and clock. */
    twinkle_dvd_stop(&dvd);
    assert(twinkle_dvd_frame(&dvd, 278, &prog, &age) == 0);
    assert(prog == 0 && age == 0);

    /* Attract Intro Card: seek(1) without play() starts at age 0 when unblanked. */
    twinkle_dvd_seek(&dvd, 1);
    twinkle_dvd_set_visible(&dvd, 1, 500);
    assert(twinkle_dvd_frame_checked(&dvd, 501, &prog, &age) == 1);
    assert(prog == 1 && age == 0 && dvd.clock_regressions == 0);
    assert(twinkle_dvd_frame_checked(&dvd, 502, &prog, &age) == 1);
    assert(prog == 1 && age == 1 && dvd.clock_regressions == 0);

    /* Non-monotonic VBlank tick (e.g. RNG mutating the frame clock) is detected. */
    assert(twinkle_dvd_frame_checked(&dvd, 500, &prog, &age) == 1);
    assert(dvd.clock_regressions == 1);

    /* Null-safe font string helper handles empty/unloaded pages cleanly. */
    TwinkleGpu *gpu = twinkle_gpu_create();
    twinkle_gpu_begin_frame(gpu);
    twinkle_gpu_queue_font_string(gpu, 240, 10, 20, 8, 4096, 0, 0, 0, 128, 128, 128, "AB\nC");
    twinkle_gpu_destroy(gpu);

    printf("test_dvd_sync_state_machine: ok\n");
}

static void put_rf5c_field(uint8_t *p, int offset, int count, uint32_t value) {
    for (int i = count - 1; i >= 0; i--) {
        p[(offset + i) ^ 1] = (uint8_t)(value & 0xffu);
        value >>= 8;
    }
}

static void test_audio_song_cache(void) {
    /* Build a compact synthetic Twinklele RF5C400 HDD image with 4 songs (IDs 3..6). */
    TwinkleAudioConfig cfg = twinkle_audio_default_config();
    cfg.system_sector = 0;
    cfg.system_size = 0x10000u;
    cfg.system_payload_offset = 0x1000u;
    cfg.song_base_sector = 0x80u;      /* 0x10000 bytes */
    cfg.song_sector_stride = 0x40u;    /* 0x8000 bytes per song */
    cfg.song_payload_offset = 0x6000u; /* chart table at 0x2000..0x6000, PCM at 0x6000..0x8000 */
    cfg.chart_table_offset = 0x2000u;
    cfg.read_header_geometry = 0;
    cfg.song_cache_slots = 3;

    const size_t total_size = (size_t)(cfg.song_base_sector + 4u * cfg.song_sector_stride) * 512u;
    uint8_t *img = (uint8_t *)calloc(1, total_size);
    assert(img != NULL);

    /* System bank sample 1: short positive pulse. */
    put_rf5c_field(img, 2, 2, 44100u);
    put_rf5c_field(img, 5, 1, 64u);
    put_rf5c_field(img, 6, 3, 0u);
    put_rf5c_field(img, 9, 3, 63u);
    int16_t *sys_pcm = (int16_t *)(img + cfg.system_payload_offset);
    for (int i = 0; i < 64; i++) sys_pcm[i] = 4000;

    /* Four song banks (IDs 3, 4, 5, 6), each with unique chart marker + unique PCM amplitude. */
    for (unsigned song = 3; song <= 6; song++) {
        uint8_t *base = img + (size_t)(cfg.song_base_sector + (song - 3u) * cfg.song_sector_stride) * 512u;
        put_rf5c_field(base, 2, 2, 44100u);
        put_rf5c_field(base, 5, 1, 64u);
        put_rf5c_field(base, 6, 3, 0u);
        put_rf5c_field(base, 9, 3, 127u);
        memset(base + cfg.chart_table_offset, (int)(0xA0u + song), TWINKLE_AUDIO_CHART_PAGE_SIZE);
        int16_t *pcm = (int16_t *)(base + cfg.song_payload_offset);
        for (int i = 0; i < 128; i++) pcm[i] = (int16_t)(song * 1000);
    }

    const char *path = "build/test_hdd.img";
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(img, 1, total_size, f) == total_size);
    fclose(f);
    free(img);

    TwinkleAudio *a = twinkle_audio_create(&cfg);
    assert(a != NULL);
    assert(twinkle_audio_open_disk(a, path) == 1);
    assert(twinkle_audio_is_system_bank(a) == 1);

    /* Prefetch song 4 while system bank stays active and voices stay alive. */
    twinkle_audio_trigger(a, 1);
    assert(twinkle_audio_active_voices(a) == 1);
    assert(twinkle_audio_prefetch_song(a, 4) == 1);
    assert(twinkle_audio_is_system_bank(a) == 1);
    assert(twinkle_audio_active_voices(a) == 1);

    /* Load song 4 (cache hit), then songs 3, 5, 6 (LRU eviction across 3 slots). */
    uint8_t chart[TWINKLE_AUDIO_CHART_PAGE_SIZE];
    assert(twinkle_audio_load_song(a, 4, 0, chart) == 1);
    assert(twinkle_audio_is_system_bank(a) == 0);
    assert(chart[0] == 0xA4u && chart[TWINKLE_AUDIO_CHART_PAGE_SIZE - 1] == 0xA4u);

    assert(twinkle_audio_load_song(a, 3, 0, chart) == 1);
    assert(chart[0] == 0xA3u);
    assert(twinkle_audio_load_song(a, 5, 0, chart) == 1);
    assert(chart[0] == 0xA5u);
    assert(twinkle_audio_load_song(a, 6, 0, chart) == 1);
    assert(chart[0] == 0xA6u);

    /* Command 0x08 restores system bank cleanly. */
    twinkle_audio_command(a, 0x08u);
    assert(twinkle_audio_is_system_bank(a) == 1);

    twinkle_audio_destroy(a);
    remove(path);
    printf("test_audio_song_cache: ok\n");
}

static int top_red_row(const uint32_t *px) {
    for (int y = 0; y < TWINKLE_SCREEN_H * 4; y++) {
        if (px[y * TWINKLE_SCREEN_W + 1] == 0xffff0000u) return y;
    }
    return -1;
}

static void test_gpu_smooth_view(void) {
    static uint8_t tim[72];
    memset(tim, 0, sizeof(tim));
    tim[0] = 16; tim[4] = 8; tim[8] = 44;
    tim[20 + 2] = 0x1f;                 /* CLUT entry 1 = red */
    tim[52] = 20;                       /* image block length */
    tim[60] = 1; tim[62] = 4;           /* 1 halfword (4 px) x 4 rows */
    memset(tim + 64, 0x11, 8);
    TwinkleGpu *gpu = twinkle_gpu_create();
    assert(gpu != NULL);
    assert(twinkle_gpu_parse_tim(gpu, 0, tim, sizeof(tim)));
    static uint32_t one[TWINKLE_SCREEN_W * TWINKLE_SCREEN_H];
    static uint32_t base[TWINKLE_SCREEN_W * TWINKLE_SCREEN_H];
    static uint32_t big[TWINKLE_SCREEN_W * TWINKLE_SCREEN_H * 4];

    TwinkleSpriteMotion motion = { 0x8000, 2 << 16, 0x7fffffff };
    twinkle_gpu_begin_frame(gpu);
    twinkle_gpu_queue_rect(gpu, 200, 0, 0, 8, 240, 0, 0, 255, 255);
    twinkle_gpu_queue_tim_sprite_motion(gpu, 10, 0, 0, 10, 4, 4, 0, 0, 0,
                                        128, 128, 128, 4096, 4096, &motion);

    twinkle_gpu_render(gpu, base, 1);
    TwinkleGpuView view = { 1, 0, 0, TWINKLE_GPU_OT_LEVELS - 1, 1 };
    twinkle_gpu_render_view(gpu, one, &view);
    assert(memcmp(one, base, sizeof(base)) == 0);
    assert(base[9 * TWINKLE_SCREEN_W] == 0xff0000ffu);
    assert(base[10 * TWINKLE_SCREEN_W] == 0xffff0000u);
    assert(base[14 * TWINKLE_SCREEN_W] == 0xff0000ffu);

    view.scale_y = 4;
    twinkle_gpu_render_view(gpu, big, &view);
    assert(top_red_row(big) == 42);                       /* 10.5 lines */
    assert(big[41 * TWINKLE_SCREEN_W + 1] == 0xff0000ffu);
    assert(big[57 * TWINKLE_SCREEN_W + 1] == 0xffff0000u);
    assert(big[58 * TWINKLE_SCREEN_W + 1] == 0xff0000ffu);
    view.phase = 0x8000;
    twinkle_gpu_render_view(gpu, big, &view);
    assert(top_red_row(big) == 46);                       /* +1 line per half tick */
    view.phase = -0x8000;
    twinkle_gpu_render_view(gpu, big, &view);
    assert(top_red_row(big) == 38);

    /* Movement stops at the limit and never pulls a sprite backward. */
    motion.limit = 11 << 16;
    twinkle_gpu_begin_frame(gpu);
    twinkle_gpu_queue_tim_sprite_motion(gpu, 10, 0, 0, 10, 4, 4, 0, 0, 0,
                                        128, 128, 128, 4096, 4096, &motion);
    view.phase = 0x10000;
    twinkle_gpu_render_view(gpu, big, &view);
    assert(top_red_row(big) == 44);
    motion.limit = 10 << 16;
    twinkle_gpu_begin_frame(gpu);
    twinkle_gpu_queue_tim_sprite_motion(gpu, 10, 0, 0, 10, 4, 4, 0, 0, 0,
                                        128, 128, 128, 4096, 4096, &motion);
    twinkle_gpu_render_view(gpu, big, &view);
    assert(top_red_row(big) == 42);

    /* Priority ranges split layers without clearing. */
    twinkle_gpu_queue_rect(gpu, 200, 0, 0, 8, 240, 0, 0, 255, 255);
    TwinkleGpuView back = { 4, 0, 11, TWINKLE_GPU_OT_LEVELS - 1, 1 };
    twinkle_gpu_render_view(gpu, big, &back);
    assert(top_red_row(big) == -1 && big[1] == 0xff0000ffu);
    TwinkleGpuView front = { 4, 0, 0, 10, 0 };
    twinkle_gpu_render_view(gpu, big, &front);
    assert(top_red_row(big) == 42 && big[1] == 0xff0000ffu);
    twinkle_gpu_destroy(gpu);

    TwinkleTickClock clock = { 0, 0 };
    assert(twinkle_tick_clock_phase(&clock, 5) == 0);
    twinkle_tick_clock_step(&clock, 1000000000ULL);
    int half = twinkle_tick_clock_phase(&clock, 1000000000ULL + TWINKLE_TICK_NS / 2);
    assert(half >= 32767 && half <= 32768);
    twinkle_tick_clock_step(&clock, 1000000000ULL + TWINKLE_TICK_NS + 16000);
    assert(clock.base_ns == 1000000000ULL + TWINKLE_TICK_NS + 1000);
    assert(twinkle_tick_clock_phase(&clock, clock.base_ns + 10 * TWINKLE_TICK_NS) == 65536);
    assert(twinkle_tick_clock_phase(&clock, clock.base_ns - 10 * TWINKLE_TICK_NS) == -65536);
    twinkle_tick_clock_step(&clock, 9000000000ULL);
    assert(clock.base_ns == 9000000000ULL);
    printf("test_gpu_smooth_view: ok\n");
}

static void test_cli_parse(void) {
    TwinkleDesktopOptions opts;
    char *argv_default[] = { "run" };
    assert(twinkle_cli_parse(1, argv_default, &opts) == TWINKLE_CLI_OK);
    assert(!opts.show_marquee && !opts.float_window && !opts.no_video && !opts.autoplay);
    assert(!opts.debug);
    assert(opts.volume_percent == 100);

    char *argv_full[] = {
        "run", "--video-dir", "/tmp/v", "--no-video", "--marquee", "--float", "--debug",
        "--autoplay", "--unlock-all", "--another-preview", "--show-device-check",
        "--song-select-timeout", "99", "--backup", "/tmp/b", "--sound-hdd", "/tmp/s",
        "--program", "/tmp/p", "--frames", "/tmp/f", "--intro-video", "/tmp/i"
    };
    assert(twinkle_cli_parse((int)(sizeof(argv_full) / sizeof(argv_full[0])), argv_full, &opts) == TWINKLE_CLI_OK);
    assert(opts.show_marquee && opts.float_window && opts.no_video && opts.video_dir == NULL);
    assert(opts.debug);
    assert(opts.autoplay && opts.unlock_all && opts.another_preview && opts.show_device_check);
    assert(opts.song_select_timeout == 99);
    assert(strcmp(opts.backup_path, "/tmp/b") == 0);
    assert(strcmp(opts.sound_hdd, "/tmp/s") == 0);
    assert(strcmp(opts.program_dir, "/tmp/p") == 0);
    assert(strcmp(opts.frames_dir, "/tmp/f") == 0);
    assert(strcmp(opts.intro_video, "/tmp/i") == 0);

    assert(!opts.smooth_notes && opts.render_scale == 0);
    char *argv_smooth[] = { "run", "--smooth-notes" };
    assert(twinkle_cli_parse(2, argv_smooth, &opts) == TWINKLE_CLI_OK);
    assert(opts.smooth_notes && opts.render_scale == 4);
    char *argv_scale[] = { "run", "--render-scale", "2", "--smooth-notes" };
    assert(twinkle_cli_parse(4, argv_scale, &opts) == TWINKLE_CLI_OK);
    assert(opts.smooth_notes && opts.render_scale == 2);
    char *argv_bad_scale[] = { "run", "--render-scale", "9" };
    assert(twinkle_cli_parse(3, argv_bad_scale, &opts) == TWINKLE_CLI_ERROR);

    char *argv_bad[] = { "run", "--no-marquee" };
    assert(twinkle_cli_parse(2, argv_bad, &opts) == TWINKLE_CLI_ERROR);

    char *argv_bad_timeout[] = { "run", "--song-select-timeout", "0" };
    assert(twinkle_cli_parse(3, argv_bad_timeout, &opts) == TWINKLE_CLI_ERROR);

    char *argv_volume[] = { "run", "--volume", "10" };
    assert(twinkle_cli_parse(3, argv_volume, &opts) == TWINKLE_CLI_OK);
    assert(opts.volume_percent == 10);
    argv_volume[2] = "0";
    assert(twinkle_cli_parse(3, argv_volume, &opts) == TWINKLE_CLI_OK);
    assert(opts.volume_percent == 0);
    argv_volume[2] = "100";
    assert(twinkle_cli_parse(3, argv_volume, &opts) == TWINKLE_CLI_OK);
    assert(opts.volume_percent == 100);
    assert(twinkle_cli_parse(2, argv_volume, &opts) == TWINKLE_CLI_ERROR);
    char *invalid_volumes[] = { "", "-1", "101", "10.5", "loud" };
    for (size_t i = 0; i < sizeof(invalid_volumes) / sizeof(invalid_volumes[0]); ++i) {
        argv_volume[2] = invalid_volumes[i];
        assert(twinkle_cli_parse(3, argv_volume, &opts) == TWINKLE_CLI_ERROR);
    }
    printf("test_cli_parse: ok\n");
}

int main(void) {
    test_pacing();
    test_audio_loop_dedup_and_stereo();
    test_io_marquee_and_backup();
    test_gpu_prims_and_bmp();
    test_gpu_smooth_view();
    test_dvd_sync_state_machine();
    test_audio_song_cache();
    test_cli_parse();
    return 0;
}
