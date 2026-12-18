#ifndef TWINK_AUDIO_H
#define TWINK_AUDIO_H

#include <stddef.h>
#include <stdint.h>
#include "twink/pacing.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    TWINK_AUDIO_VOICES = 64,
    TWINK_AUDIO_MAX_SAMPLES = 256,
    TWINK_AUDIO_CHART_PAGE_SIZE = 0x4000,
    TWINK_AUDIO_SYNTH_SAMPLES = 32,
    TWINK_AUDIO_MAX_SONG_CACHE = 4
};

/* Per-game Twinkle sound HDD layout parameters.
 * Pass NULL to twink_audio_open_disk() for standard 1st/2nd/3rd Style defaults
 * (system bank at sector 0x11000, songs at header base_sector/stride or 0x40000 / 0xd000). */
typedef struct TwinkAudioConfig {
    uint32_t system_sector;
    uint32_t system_size;
    uint32_t system_payload_offset;
    uint32_t song_base_sector;
    uint32_t song_sector_stride;
    uint32_t song_payload_offset;
    uint32_t chart_table_offset;
    int read_header_geometry; /* If non-zero, read song base/stride from HDD header bytes 34..41 when valid. */
    int song_cache_slots;     /* LRU song-bank cache slots (1..TWINK_AUDIO_MAX_SONG_CACHE; default 3). */
} TwinkAudioConfig;

typedef struct TwinkAudio TwinkAudio;

/* Return default Twinkle RF5C400 HDD layout (matches 1st/2nd/3rd Style). */
TwinkAudioConfig twink_audio_default_config(void);

/* Create/destroy an independent Twinkle RF5C400 sound-board instance. */
TwinkAudio *twink_audio_create(const TwinkAudioConfig *config);
void twink_audio_destroy(TwinkAudio *audio);

/* Initialize built-in synthesized fallback SFX bank (no HDD required). */
int twink_audio_init_synth(TwinkAudio *audio);

/* Open a raw Bemani Twinkle sound HDD image and load the RF5C400 system bank. */
int twink_audio_open_disk(TwinkAudio *audio, const char *path);

/* Register an in-memory custom sample (useful for unit tests or custom banks). */
int twink_audio_set_sample(TwinkAudio *audio, int id, const int16_t *pcm,
                           uint32_t length, uint32_t loop, uint32_t rate,
                           uint8_t pan, int interleaved);

/* Switch active bank back to the system bank (or synth fallback) and clear active voices. */
void twink_audio_select_system_bank(TwinkAudio *audio);
int twink_audio_is_system_bank(const TwinkAudio *audio);

/* Pre-load a song bank into the LRU cache without switching active bank or silencing voices.
 * Returns 1 on success (or cache hit), 0 if no disk is open, -1 on error. */
int twink_audio_prefetch_song(TwinkAudio *audio, unsigned song);

/* Load a song bank (using LRU cache if present) + optional 16 KiB chart page (variant 0..3).
 * Returns 1 on success, 0 if no disk is open, -1 on invalid song/variant or read error. */
int twink_audio_load_song(TwinkAudio *audio, unsigned song, unsigned variant, void *chart_out);

/* Handle 24-bit/8-bit sound-CPU IO commands:
 *   0x08       -> reload system bank and clear voices
 *   0x51/0x52  -> silence all active voices */
void twink_audio_command(TwinkAudio *audio, unsigned command);

/* Trigger a sample ID (1..255). Already-playing looping samples (loop > 0) are
 * deduplicated to match Twinkle 68000 BGM behavior; non-looping SFX stack polyphonically. */
void twink_audio_trigger(TwinkAudio *audio, int sample_id);

/* Query active voice count (for diagnostics and tests). */
int twink_audio_active_voices(const TwinkAudio *audio);

/* Render one NTSC VBlank (~737 frames) of interleaved stereo float PCM.
 * Optionally triggers `sound_count` sample commands before mixing.
 * Returns the number of stereo frames written to `stereo_out`. */
int twink_audio_tick(TwinkAudio *audio, const uint16_t *sounds, int sound_count, float *stereo_out);

#ifdef __cplusplus
}
#endif

#endif /* TWINK_AUDIO_H */
