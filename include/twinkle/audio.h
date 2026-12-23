#ifndef TWINKLE_AUDIO_H
#define TWINKLE_AUDIO_H

#include <stddef.h>
#include <stdint.h>
#include "twinkle/pacing.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    TWINKLE_AUDIO_VOICES = 64,
    TWINKLE_AUDIO_MAX_SAMPLES = 256,
    TWINKLE_AUDIO_CHART_PAGE_SIZE = 0x4000,
    TWINKLE_AUDIO_SYNTH_SAMPLES = 32,
    TWINKLE_AUDIO_MAX_SONG_CACHE = 4
};

/* Per-game Twinklele sound HDD layout parameters.
 * Pass NULL to twinkle_audio_open_disk() for standard 1st/2nd/3rd Style defaults
 * (system bank at sector 0x11000, songs at header base_sector/stride or 0x40000 / 0xd000). */
typedef struct TwinkleAudioConfig {
    uint32_t system_sector;
    uint32_t system_size;
    uint32_t system_payload_offset;
    uint32_t song_base_sector;
    uint32_t song_sector_stride;
    uint32_t song_payload_offset;
    uint32_t chart_table_offset;
    int read_header_geometry; /* If non-zero, read song base/stride from HDD header bytes 34..41 when valid. */
    int song_cache_slots;     /* LRU song-bank cache slots (1..TWINKLE_AUDIO_MAX_SONG_CACHE; default 3). */
} TwinkleAudioConfig;

typedef struct TwinkleAudio TwinkleAudio;

/* Return default Twinklele RF5C400 HDD layout (matches 1st/2nd/3rd Style). */
TwinkleAudioConfig twinkle_audio_default_config(void);

/* Create/destroy an independent Twinklele RF5C400 sound-board instance. */
TwinkleAudio *twinkle_audio_create(const TwinkleAudioConfig *config);
void twinkle_audio_destroy(TwinkleAudio *audio);

/* Initialize built-in synthesized fallback SFX bank (no HDD required). */
int twinkle_audio_init_synth(TwinkleAudio *audio);

/* Open a raw Bemani Twinklele sound HDD image and load the RF5C400 system bank. */
int twinkle_audio_open_disk(TwinkleAudio *audio, const char *path);

/* Register an in-memory custom sample (useful for unit tests or custom banks). */
int twinkle_audio_set_sample(TwinkleAudio *audio, int id, const int16_t *pcm,
                           uint32_t length, uint32_t loop, uint32_t rate,
                           uint8_t pan, int interleaved);

/* Switch active bank back to the system bank (or synth fallback) and clear active voices. */
void twinkle_audio_select_system_bank(TwinkleAudio *audio);
int twinkle_audio_is_system_bank(const TwinkleAudio *audio);

/* Pre-load a song bank into the LRU cache without switching active bank or silencing voices.
 * Returns 1 on success (or cache hit), 0 if no disk is open, -1 on error. */
int twinkle_audio_prefetch_song(TwinkleAudio *audio, unsigned song);

/* Load a song bank (using LRU cache if present) + optional 16 KiB chart page (variant 0..3).
 * Returns 1 on success, 0 if no disk is open, -1 on invalid song/variant or read error. */
int twinkle_audio_load_song(TwinkleAudio *audio, unsigned song, unsigned variant, void *chart_out);

/* Handle 24-bit/8-bit sound-CPU IO commands:
 *   0x08       -> reload system bank and clear voices
 *   0x51/0x52  -> silence all active voices */
void twinkle_audio_command(TwinkleAudio *audio, unsigned command);

/* Trigger a sample ID (1..255). Already-playing looping samples (loop > 0) are
 * deduplicated to match Twinklele 68000 BGM behavior; non-looping SFX stack polyphonically. */
void twinkle_audio_trigger(TwinkleAudio *audio, int sample_id);

/* Stop every voice playing this sample in the current bank, leaving others alone. */
void twinkle_audio_stop_sample(TwinkleAudio *audio, int sample_id);

/* Query active voice count (for diagnostics and tests). */
int twinkle_audio_active_voices(const TwinkleAudio *audio);

/* Render one NTSC VBlank (~737 frames) of interleaved stereo float PCM.
 * Optionally triggers `sound_count` sample commands before mixing.
 * Returns the number of stereo frames written to `stereo_out`. */
int twinkle_audio_tick(TwinkleAudio *audio, const uint16_t *sounds, int sound_count, float *stereo_out);

#ifdef __cplusplus
}
#endif

#endif /* TWINKLE_AUDIO_H */
