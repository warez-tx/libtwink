#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "twink/twink.h"

static void test_pacing(void) {
    const uint64_t start = 1000000000ULL;
    uint64_t due = twink_next_deadline(0, start);
    assert(due == start + TWINK_TICK_NS / 2);

    TwinkAudio *audio = twink_audio_create(NULL);
    assert(audio != NULL);
    float stereo[2 * TWINK_AUDIO_MAX_FRAMES];
    uint64_t samples = 0;
    for (int i = 0; i < 6000; i++) {
        uint64_t ready = (i % 2) ? (due + 1000000ULL) : (due - 5000000ULL);
        due = twink_next_deadline(due, ready);
        samples += (uint64_t)twink_audio_tick(audio, NULL, 0, stereo);
    }
    uint64_t elapsed = due - start - TWINK_TICK_NS / 2;
    assert(elapsed > 100290000000ULL && elapsed < 100291000000ULL);
    uint64_t expected = elapsed * TWINK_AUDIO_RATE / 1000000000ULL;
    assert(samples + 1 >= expected && samples <= expected + 1);
    uint64_t stalled = due + 5 * TWINK_TICK_NS;
    assert(twink_next_deadline(due, stalled) == stalled + TWINK_TICK_NS / 2);
    twink_audio_destroy(audio);
    printf("test_pacing: ok\n");
}

static void test_audio_loop_dedup_and_stereo(void) {
    TwinkAudio *audio = twink_audio_create(NULL);
    assert(audio != NULL);
    assert(twink_audio_init_synth(audio));

    /* Non-looping synth one-shots should stack polyphonically. */
    float stereo[2 * TWINK_AUDIO_MAX_FRAMES];
    uint16_t sfx[2] = { 1, 1 };
    int n = twink_audio_tick(audio, sfx, 2, stereo);
    assert(n > 700);
    assert(twink_audio_active_voices(audio) == 2);
    twink_audio_command(audio, 0x52);
    assert(twink_audio_active_voices(audio) == 0);

    /* Interleaved stereo looping BGM samples must deduplicate on re-trigger. */
    int16_t bgm_pcm[2 * 1024];
    for (int i = 0; i < 1024; i++) {
        bgm_pcm[2 * i] = 16384;      /* Left  = +0.25 */
        bgm_pcm[2 * i + 1] = -8192;  /* Right = -0.125 */
    }
    assert(twink_audio_set_sample(audio, 7, bgm_pcm, 1024, 1024, TWINK_AUDIO_RATE, 64, 1));
    uint16_t bgm[1] = { 7 };
    twink_audio_tick(audio, bgm, 1, stereo);
    assert(twink_audio_active_voices(audio) == 1);
    assert(fabsf(stereo[0] - 0.25f) < 1e-4f);
    assert(fabsf(stereo[1] + 0.125f) < 1e-4f);

    /* Re-triggering sample 7 must keep 1 voice (not double amplitude to 0.5). */
    twink_audio_tick(audio, bgm, 1, stereo);
    assert(twink_audio_active_voices(audio) == 1);
    assert(fabsf(stereo[0] - 0.25f) < 1e-4f);

    /* IO command 0x08 resets to system/synth bank and silences voices. */
    twink_audio_command(audio, 0x08);
    assert(twink_audio_active_voices(audio) == 0);
    assert(twink_audio_is_system_bank(audio));

    twink_audio_destroy(audio);
    printf("test_audio_loop_dedup_and_stereo: ok\n");
}

static void test_io_marquee_and_backup(void) {
    TwinkIoState io;
    twink_io_reset(&io);
    assert(strcmp(io.marquee.columns, "         ") == 0);

    const char *msg = "3RD STYLE";
    for (int i = 0; i < TWINK_MARQUEE_COLUMNS; i++) {
        uint16_t pkt = (uint16_t)(0x1000u | ((unsigned)i << 8) | (unsigned char)msg[i]);
        assert(twink_io_panel_command(&io, pkt) == 1);
    }
    assert(strcmp(io.marquee.columns, "3RD STYLE") == 0);
    assert(twink_io_panel_command(&io, 0x0013u) == 0);

    twink_io_update_input(&io, TWINK_START_1P | TWINK_VEFX, 3, -2);
    assert(io.edge_keys == (TWINK_START_1P | TWINK_VEFX));
    assert(io.turntable_pos[0] == 3);
    assert(io.turntable_pos[1] == 254);

    twink_io_update_input(&io, TWINK_START_1P | TWINK_VEFX, 0, 0);
    assert(io.edge_keys == 0);
    assert(io.held_keys == (TWINK_START_1P | TWINK_VEFX));

    const char *path = "build/test_backup.bin";
    uint32_t save_data[4] = { 0x11223344u, 0x55667788u, 0x99aabbccu, 0xddeeff00u };
    uint32_t load_data[4] = { 0 };
    int loaded = 0;
    assert(twink_backup_save(path, save_data, sizeof(save_data)) == 1);
    assert(twink_backup_load(path, load_data, sizeof(load_data), &loaded) == 1);
    assert(loaded == 1);
    assert(memcmp(save_data, load_data, sizeof(save_data)) == 0);
    remove(path);

    loaded = 1;
    assert(twink_backup_load("build/nonexistent_backup.bin", load_data, sizeof(load_data), &loaded) == 1);
    assert(loaded == 0);
    printf("test_io_marquee_and_backup: ok\n");
}

static void test_gpu_prims_and_bmp(void) {
    TwinkGpu *gpu = twink_gpu_create();
    assert(gpu != NULL);
    static uint32_t pixels[TWINK_SCREEN_W * TWINK_SCREEN_H];

    twink_gpu_begin_frame(gpu);
    /* Priority 20 (behind) draws red, priority 10 (front) draws green. */
    twink_gpu_queue_rect(gpu, 20, 10, 10, 20, 20, 255, 0, 0, 255);
    twink_gpu_queue_rect(gpu, 10, 15, 15, 10, 10, 0, 255, 0, 255);
    /* Equal-priority PSX OT LIFO: second insert at priority 10 draws BEFORE first,
     * so the earlier insert (green) remains on top where they overlap. */
    twink_gpu_queue_rect(gpu, 10, 15, 15, 10, 10, 0, 0, 255, 255);
    twink_gpu_queue_line(gpu, 5, 0, 0, 31, 0, 0, 0, 255);
    assert(twink_gpu_prim_count(gpu) == 4);

    twink_gpu_render(gpu, pixels, 1);
    assert(pixels[12 * TWINK_SCREEN_W + 12] == 0xffff0000u);
    assert(pixels[18 * TWINK_SCREEN_W + 18] == 0xff00ff00u);
    assert(pixels[0 * TWINK_SCREEN_W + 10] == 0xff0000ffu);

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

    assert(twink_gpu_parse_mgp(gpu, col_mgp, sizeof(col_mgp), 1) == 1);
    assert(twink_gpu_parse_mgp(gpu, tex_mgp, sizeof(tex_mgp), 0) == 1);
    assert(twink_gpu_page_loaded(gpu, 10, 5) == 1);

    twink_gpu_begin_frame(gpu);
    twink_gpu_queue_rect(gpu, 20, 0, 0, 16, 16, 0, 0, 255, 255); /* blue bg */
    /* ABR 1 (additive) on STP pixel: blue (0,0,255) + green (0,255,0) = cyan (0,255,255). */
    twink_gpu_queue_sprite(gpu, 10, 0, 0, 8, 8, 10, 0, 0, 5, 0,
                           (1u << 30) | (1u << 28), 128, 128, 128, 4096, 4096);
    twink_gpu_render(gpu, pixels, 1);
    assert(pixels[0] == 0xffff0000u); /* index 1: opaque red */
    assert(pixels[1] == 0xff00ffffu); /* index 2: STP additive green over blue = cyan */

    /* CLUT strip upload updates palette entry 1 from red to white (0x7fff). */
    uint16_t white = 0x7fffu;
    assert(twink_gpu_upload_clut_strip(gpu, 5, 1, 1, &white) == 1);
    twink_gpu_render(gpu, pixels, 1);
    assert(pixels[0] == 0xffffffffu);

    const char *bmp = "build/test_frame.bmp";
    assert(twink_gpu_save_bmp(bmp, pixels) == 1);
    FILE *f = fopen(bmp, "rb");
    assert(f != NULL);
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fclose(f);
    assert(sz == 54 + TWINK_SCREEN_W * TWINK_SCREEN_H * 3);
    remove(bmp);

    twink_gpu_destroy(gpu);
    printf("test_gpu_prims_and_bmp: ok\n");
}

static void test_dvd_sync_state_machine(void) {
    TwinkDvd dvd;
    unsigned prog = 99;
    int age = 99;

    twink_dvd_reset(&dvd);
    assert(twink_dvd_frame(&dvd, 0, &prog, &age) == 0);
    assert(prog == 0 && age == 0);

    /* Stage Gameplay Single Play: seek(7) -> play(100) -> hidden during 112-frame fade -> reveal at 212. */
    twink_dvd_seek(&dvd, 7);
    assert(twink_dvd_frame(&dvd, 100, &prog, &age) == 0);
    twink_dvd_play(&dvd, 100);
    assert(twink_dvd_frame(&dvd, 150, &prog, &age) == 0); /* overlay still off */
    twink_dvd_set_visible(&dvd, 1, 212);
    assert(twink_dvd_frame(&dvd, 213, &prog, &age) == 1);
    assert(prog == 7 && age == 112);

    /* Double Play reveal (+64 ticks later): playback clock was not reset by overlay switch. */
    twink_dvd_set_visible(&dvd, 0, 213);
    assert(twink_dvd_frame(&dvd, 250, &prog, &age) == 0);
    twink_dvd_set_visible(&dvd, 1, 276);
    assert(twink_dvd_frame(&dvd, 277, &prog, &age) == 1);
    assert(prog == 7 && age == 176);

    /* Stop clears program and clock. */
    twink_dvd_stop(&dvd);
    assert(twink_dvd_frame(&dvd, 278, &prog, &age) == 0);
    assert(prog == 0 && age == 0);

    /* Attract Intro Card: seek(1) without play() starts at age 0 when unblanked. */
    twink_dvd_seek(&dvd, 1);
    twink_dvd_set_visible(&dvd, 1, 500);
    assert(twink_dvd_frame(&dvd, 501, &prog, &age) == 1);
    assert(prog == 1 && age == 0);
    assert(twink_dvd_frame(&dvd, 502, &prog, &age) == 1);
    assert(prog == 1 && age == 1);

    printf("test_dvd_sync_state_machine: ok\n");
}

static void put_rf5c_field(uint8_t *p, int offset, int count, uint32_t value) {
    for (int i = count - 1; i >= 0; i--) {
        p[(offset + i) ^ 1] = (uint8_t)(value & 0xffu);
        value >>= 8;
    }
}

static void test_audio_song_cache(void) {
    /* Build a compact synthetic Twinkle RF5C400 HDD image with 4 songs (IDs 3..6). */
    TwinkAudioConfig cfg = twink_audio_default_config();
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
        memset(base + cfg.chart_table_offset, (int)(0xA0u + song), TWINK_AUDIO_CHART_PAGE_SIZE);
        int16_t *pcm = (int16_t *)(base + cfg.song_payload_offset);
        for (int i = 0; i < 128; i++) pcm[i] = (int16_t)(song * 1000);
    }

    const char *path = "build/test_hdd.img";
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(img, 1, total_size, f) == total_size);
    fclose(f);
    free(img);

    TwinkAudio *a = twink_audio_create(&cfg);
    assert(a != NULL);
    assert(twink_audio_open_disk(a, path) == 1);
    assert(twink_audio_is_system_bank(a) == 1);

    /* Prefetch song 4 while system bank stays active and voices stay alive. */
    twink_audio_trigger(a, 1);
    assert(twink_audio_active_voices(a) == 1);
    assert(twink_audio_prefetch_song(a, 4) == 1);
    assert(twink_audio_is_system_bank(a) == 1);
    assert(twink_audio_active_voices(a) == 1);

    /* Load song 4 (cache hit), then songs 3, 5, 6 (LRU eviction across 3 slots). */
    uint8_t chart[TWINK_AUDIO_CHART_PAGE_SIZE];
    assert(twink_audio_load_song(a, 4, 0, chart) == 1);
    assert(twink_audio_is_system_bank(a) == 0);
    assert(chart[0] == 0xA4u && chart[TWINK_AUDIO_CHART_PAGE_SIZE - 1] == 0xA4u);

    assert(twink_audio_load_song(a, 3, 0, chart) == 1);
    assert(chart[0] == 0xA3u);
    assert(twink_audio_load_song(a, 5, 0, chart) == 1);
    assert(chart[0] == 0xA5u);
    assert(twink_audio_load_song(a, 6, 0, chart) == 1);
    assert(chart[0] == 0xA6u);

    /* Command 0x08 restores system bank cleanly. */
    twink_audio_command(a, 0x08u);
    assert(twink_audio_is_system_bank(a) == 1);

    twink_audio_destroy(a);
    remove(path);
    printf("test_audio_song_cache: ok\n");
}

int main(void) {
    test_pacing();
    test_audio_loop_dedup_and_stereo();
    test_io_marquee_and_backup();
    test_gpu_prims_and_bmp();
    test_dvd_sync_state_machine();
    test_audio_song_cache();
    return 0;
}
