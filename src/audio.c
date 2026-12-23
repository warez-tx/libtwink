#define _POSIX_C_SOURCE 200809L
#include "twinkle/audio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int16_t *pcm;
    uint32_t length;
    uint8_t pan;
    uint32_t rate;
    uint32_t loop;
    int interleaved;
    int owned;
} TwinkleSample;

typedef struct {
    const TwinkleSample *sample;
    uint32_t pos;
    uint32_t fraction;
} TwinkleVoice;

enum {
    BANK_SYSTEM = 0,
    BANK_CUSTOM = 1,
    BANK_COUNT = 2
};

typedef struct {
    uint8_t *data;
    size_t data_size;
    TwinkleSample samples[TWINKLE_AUDIO_MAX_SAMPLES];
} TwinkleBank;

typedef struct {
    TwinkleBank bank;
    unsigned song;
    uint64_t lru_stamp;
} TwinkleSongCacheSlot;

struct TwinkleAudio {
    TwinkleAudioConfig cfg;
    FILE *disk;
    uint32_t song_base_sector;
    uint32_t song_sector_stride;
    int song_cache_count;
    uint64_t song_cache_clock;
    TwinkleBank banks[BANK_COUNT];
    TwinkleSongCacheSlot song_cache[TWINKLE_AUDIO_MAX_SONG_CACHE];
    int active_song_slot;
    TwinkleSample synth[TWINKLE_AUDIO_SYNTH_SAMPLES + 1];
    const TwinkleSample *active;
    int active_limit;
    TwinkleVoice voices[TWINKLE_AUDIO_VOICES];
    uint32_t phase;
};

static uint32_t rf5c_field(const uint8_t *p, int offset, int count) {
    uint32_t value = 0;
    for (int i = 0; i < count; i++) {
        value = (value << 8) | p[(offset + i) ^ 1];
    }
    return value;
}

static int seek_file(FILE *f, uint64_t offset) {
#ifdef _WIN32
    return _fseeki64(f, (int64_t)offset, SEEK_SET) == 0;
#else
    return fseeko(f, (off_t)offset, SEEK_SET) == 0;
#endif
}

TwinkleAudioConfig twinkle_audio_default_config(void) {
    TwinkleAudioConfig cfg;
    cfg.system_sector = 0x11000u;
    cfg.system_size = 0x820000u;
    cfg.system_payload_offset = 0x20000u;
    cfg.song_base_sector = 0x40000u;
    cfg.song_sector_stride = 0xd000u;
    cfg.song_payload_offset = 0x100000u;
    cfg.chart_table_offset = 0x2000u;
    cfg.read_header_geometry = 1;
    cfg.song_cache_slots = 3;
    return cfg;
}

TwinkleAudio *twinkle_audio_create(const TwinkleAudioConfig *config) {
    TwinkleAudio *audio = (TwinkleAudio *)calloc(1, sizeof(*audio));
    if (!audio) return NULL;
    audio->cfg = config ? *config : twinkle_audio_default_config();
    audio->song_base_sector = audio->cfg.song_base_sector;
    audio->song_sector_stride = audio->cfg.song_sector_stride;
    int slots = audio->cfg.song_cache_slots;
    if (slots <= 0) slots = 1;
    if (slots > TWINKLE_AUDIO_MAX_SONG_CACHE) slots = TWINKLE_AUDIO_MAX_SONG_CACHE;
    audio->song_cache_count = slots;
    audio->active_song_slot = -1;
    audio->active = audio->synth;
    audio->active_limit = TWINKLE_AUDIO_SYNTH_SAMPLES;
    return audio;
}

static void free_bank_samples(TwinkleBank *bank) {
    for (int i = 0; i < TWINKLE_AUDIO_MAX_SAMPLES; i++) {
        if (bank->samples[i].owned) {
            free(bank->samples[i].pcm);
        }
    }
    memset(bank->samples, 0, sizeof(bank->samples));
    free(bank->data);
    bank->data = NULL;
    bank->data_size = 0;
}

void twinkle_audio_destroy(TwinkleAudio *audio) {
    if (!audio) return;
    if (audio->disk) {
        fclose(audio->disk);
        audio->disk = NULL;
    }
    for (int i = 1; i <= TWINKLE_AUDIO_SYNTH_SAMPLES; i++) {
        free(audio->synth[i].pcm);
    }
    for (int b = 0; b < BANK_COUNT; b++) {
        free_bank_samples(&audio->banks[b]);
    }
    for (int s = 0; s < TWINKLE_AUDIO_MAX_SONG_CACHE; s++) {
        free_bank_samples(&audio->song_cache[s].bank);
    }
    free(audio);
}

int twinkle_audio_init_synth(TwinkleAudio *audio) {
    static const int kMidiNotes[TWINKLE_AUDIO_SYNTH_SAMPLES] = {
        60, 62, 64, 67, 69, 72, 74, 76,
        79, 81, 84, 72, 67, 64, 60, 55,
        65, 69, 72, 77, 81, 84, 86, 88,
        57, 60, 64, 69, 72, 76, 81, 84
    };
    if (!audio) return 0;
    for (int id = 1; id <= TWINKLE_AUDIO_SYNTH_SAMPLES; id++) {
        TwinkleSample *s = &audio->synth[id];
        if (s->pcm) continue;
        double hz = 440.0 * exp2((kMidiNotes[id - 1] - 69) / 12.0);
        s->pan = 64;
        s->rate = TWINKLE_AUDIO_RATE;
        s->loop = 0;
        s->interleaved = 0;
        s->owned = 1;
        s->length = TWINKLE_AUDIO_RATE / 8u;
        s->pcm = (int16_t *)malloc(s->length * sizeof(*s->pcm));
        if (!s->pcm) return 0;
        for (uint32_t i = 0; i < s->length; i++) {
            double env = fmin(1.0, i / 64.0) * pow(1.0 - (double)i / s->length, 2.0);
            double wave = sin(6.283185307179586 * hz * i / TWINKLE_AUDIO_RATE);
            s->pcm[i] = (int16_t)(14000.0 * env * wave);
        }
    }
    if (!audio->disk && audio->active == audio->synth) {
        audio->active_limit = TWINKLE_AUDIO_SYNTH_SAMPLES;
    }
    return 1;
}

static int read_rf5c_bank(TwinkleAudio *audio, TwinkleBank *bank, int is_system, uint64_t sector) {
    uint32_t size = is_system
        ? audio->cfg.system_size
        : audio->song_sector_stride * 512u;
    uint32_t payload = is_system
        ? audio->cfg.system_payload_offset
        : audio->cfg.song_payload_offset;
    if (size <= payload) return 0;
    if (!bank->data || bank->data_size != size) {
        free(bank->data);
        bank->data = (uint8_t *)malloc(size);
        bank->data_size = bank->data ? size : 0;
    }
    memset(bank->samples, 0, sizeof(bank->samples));
    if (!bank->data || !seek_file(audio->disk, sector * 512ULL) ||
        fread(bank->data, 1, size, audio->disk) != size) {
        return 0;
    }

    int16_t *pcm = (int16_t *)(bank->data + payload);
    uint32_t words = (size - payload) / 2u;
    for (uint32_t j = 0; j < words; j++) {
        uint16_t w = (uint16_t)pcm[j];
        if (w & 0x8000u) {
            pcm[j] = (int16_t)(-(int)(w & 0x7fffu));
        }
    }

    int max_records = is_system ? 255 : (4096 / 18);
    for (int id = 1; id <= max_records && id < TWINKLE_AUDIO_MAX_SAMPLES; id++) {
        const uint8_t *p = bank->data + (id - 1) * 18;
        uint32_t rate = rf5c_field(p, 2, 2);
        if (!rate || rate == 0x0a0au) break;
        uint32_t start = rf5c_field(p, 6, 3);
        uint32_t end = rf5c_field(p, 9, 3) + 1u;
        if (start >= end || end > words || rate > TWINKLE_AUDIO_RATE) return 0;
        uint32_t loop = rf5c_field(p, 12, 3);
        if (loop <= 7u || loop > end - start) {
            loop = 0;
        } else {
            /* Strip silent loop tails (1st Style one-shots end in silent loops). */
            uint32_t tail = end - loop;
            int audible = 0;
            for (uint32_t k = tail; k < end; k++) {
                if (pcm[k] != 0) {
                    audible = 1;
                    break;
                }
            }
            if (!audible) loop = 0;
        }
        int interleaved = (rf5c_field(p, 15, 1) & 0x80u) != 0;
        uint32_t channels = interleaved ? 2u : 1u;
        bank->samples[id] = (TwinkleSample){
            pcm + start,
            (end - start) / channels,
            (uint8_t)rf5c_field(p, 5, 1),
            rate,
            loop / channels,
            interleaved,
            0
        };
    }
    return bank->samples[1].pcm != NULL;
}

int twinkle_audio_open_disk(TwinkleAudio *audio, const char *path) {
    if (!audio || !path) return 0;
    if (audio->disk) {
        fclose(audio->disk);
        audio->disk = NULL;
    }
    audio->disk = fopen(path, "rb");
    if (!audio->disk) return 0;

    if (audio->cfg.read_header_geometry) {
        uint8_t hdr[64];
        if (seek_file(audio->disk, 0) && fread(hdr, 1, sizeof(hdr), audio->disk) == sizeof(hdr)) {
            uint32_t base = rf5c_field(hdr, 34, 4);
            uint32_t stride = rf5c_field(hdr, 38, 4);
            if (base >= 0x20000u && base <= 0x200000u && stride >= 0x4000u && stride <= 0x40000u) {
                audio->song_base_sector = base;
                audio->song_sector_stride = stride;
            }
        }
    }

    if (!read_rf5c_bank(audio, &audio->banks[BANK_SYSTEM], 1, audio->cfg.system_sector)) {
        fclose(audio->disk);
        audio->disk = NULL;
        return 0;
    }
    audio->active = audio->banks[BANK_SYSTEM].samples;
    audio->active_limit = 255;
    memset(audio->voices, 0, sizeof(audio->voices));
    return 1;
}

int twinkle_audio_set_sample(TwinkleAudio *audio, int id, const int16_t *pcm,
                           uint32_t length, uint32_t loop, uint32_t rate,
                           uint8_t pan, int interleaved) {
    if (!audio || id <= 0 || id >= TWINKLE_AUDIO_MAX_SAMPLES || !pcm || !length) {
        return 0;
    }
    uint32_t channels = interleaved ? 2u : 1u;
    size_t sample_words = (size_t)length * channels;
    int16_t *copy = (int16_t *)malloc(sample_words * sizeof(*copy));
    if (!copy) return 0;
    memcpy(copy, pcm, sample_words * sizeof(*copy));

    TwinkleSample *slot = &audio->banks[BANK_CUSTOM].samples[id];
    if (slot->owned) free(slot->pcm);
    *slot = (TwinkleSample){
        copy,
        length,
        pan,
        rate ? rate : TWINKLE_AUDIO_RATE,
        loop <= length ? loop : length,
        interleaved ? 1 : 0,
        1
    };
    audio->active_song_slot = -1;
    audio->active = audio->banks[BANK_CUSTOM].samples;
    audio->active_limit = 255;
    return 1;
}

void twinkle_audio_select_system_bank(TwinkleAudio *audio) {
    if (!audio) return;
    memset(audio->voices, 0, sizeof(audio->voices));
    audio->active_song_slot = -1;
    if (audio->banks[BANK_SYSTEM].data) {
        audio->active = audio->banks[BANK_SYSTEM].samples;
        audio->active_limit = 255;
    } else {
        audio->active = audio->synth;
        audio->active_limit = TWINKLE_AUDIO_SYNTH_SAMPLES;
    }
}

int twinkle_audio_is_system_bank(const TwinkleAudio *audio) {
    if (!audio) return 1;
    return audio->active_song_slot < 0;
}

static int find_or_load_song_slot(TwinkleAudio *audio, unsigned song, int allow_evict_active) {
    for (int i = 0; i < audio->song_cache_count; i++) {
        if (audio->song_cache[i].song == song && audio->song_cache[i].bank.data) {
            audio->song_cache[i].lru_stamp = ++audio->song_cache_clock;
            return i;
        }
    }
    int victim = -1;
    for (int i = 0; i < audio->song_cache_count; i++) {
        if (!allow_evict_active && i == audio->active_song_slot) continue;
        if (victim < 0 || audio->song_cache[i].lru_stamp < audio->song_cache[victim].lru_stamp) {
            victim = i;
        }
    }
    if (victim < 0) victim = 0;
    uint64_t sector = (uint64_t)audio->song_base_sector +
                      (uint64_t)(song - 3u) * (uint64_t)audio->song_sector_stride;
    if (!read_rf5c_bank(audio, &audio->song_cache[victim].bank, 0, sector)) {
        audio->song_cache[victim].song = 0;
        return -1;
    }
    audio->song_cache[victim].song = song;
    audio->song_cache[victim].lru_stamp = ++audio->song_cache_clock;
    return victim;
}

int twinkle_audio_prefetch_song(TwinkleAudio *audio, unsigned song) {
    if (!audio || !audio->disk) return 0;
    if (song < 3 || song > 255) return -1;
    return find_or_load_song_slot(audio, song, 0) >= 0 ? 1 : -1;
}

int twinkle_audio_load_song(TwinkleAudio *audio, unsigned song, unsigned variant, void *chart_out) {
    if (!audio || !audio->disk) return 0;
    if (variant > 3 || song < 3 || song > 255) return -1;
    memset(audio->voices, 0, sizeof(audio->voices));
    int slot = find_or_load_song_slot(audio, song, 1);
    if (slot < 0) return -1;
    if (chart_out) {
        const uint8_t *page = audio->song_cache[slot].bank.data +
                              audio->cfg.chart_table_offset +
                              variant * TWINKLE_AUDIO_CHART_PAGE_SIZE;
        memcpy(chart_out, page, TWINKLE_AUDIO_CHART_PAGE_SIZE);
    }
    audio->active_song_slot = slot;
    audio->active = audio->song_cache[slot].bank.samples;
    audio->active_limit = 255;
    return 1;
}

void twinkle_audio_command(TwinkleAudio *audio, unsigned command) {
    if (!audio) return;
    unsigned op = command & 0xffu;
    if (op == 0x08u) {
        twinkle_audio_select_system_bank(audio);
        return;
    }
    if (op == 0x51u || op == 0x52u) {
        memset(audio->voices, 0, sizeof(audio->voices));
    }
}

static const TwinkleSample *active_sample(const TwinkleAudio *audio, int id) {
    if (!audio || id <= 0) return NULL;
    if (audio->active == audio->synth) {
        id = ((id - 1) % TWINKLE_AUDIO_SYNTH_SAMPLES) + 1;
    } else if (id > audio->active_limit) {
        return NULL;
    }
    return &audio->active[id];
}

void twinkle_audio_stop_sample(TwinkleAudio *audio, int sample_id) {
    const TwinkleSample *sample = active_sample(audio, sample_id);
    if (!sample) return;
    for (int i = 0; i < TWINKLE_AUDIO_VOICES; i++) {
        if (audio->voices[i].sample == sample) audio->voices[i].sample = NULL;
    }
}

void twinkle_audio_trigger(TwinkleAudio *audio, int sample_id) {
    const TwinkleSample *s = active_sample(audio, sample_id);
    if (!s || !s->pcm) return;

    /* Twinklele sound CPU deduplicates already-playing looping BGM samples
     * (e.g. Mode Select -> Expert Course Select re-triggering select BGM). */
    if (s->loop > 0) {
        for (int i = 0; i < TWINKLE_AUDIO_VOICES; i++) {
            if (audio->voices[i].sample == s) {
                return;
            }
        }
    }

    for (int i = 0; i < TWINKLE_AUDIO_VOICES; i++) {
        if (!audio->voices[i].sample) {
            audio->voices[i] = (TwinkleVoice){ s, 0, 0 };
            return;
        }
    }
}

int twinkle_audio_active_voices(const TwinkleAudio *audio) {
    if (!audio) return 0;
    int count = 0;
    for (int i = 0; i < TWINKLE_AUDIO_VOICES; i++) {
        if (audio->voices[i].sample) count++;
    }
    return count;
}

int twinkle_audio_tick(TwinkleAudio *audio, const uint16_t *sounds, int sound_count, float *stereo_out) {
    if (!audio || !stereo_out) return 0;
    audio->phase += TWINKLE_AUDIO_RATE * TWINKLE_VBLANK_DEN;
    uint32_t frames = audio->phase / TWINKLE_VBLANK_NUM;
    audio->phase %= TWINKLE_VBLANK_NUM;
    memset(stereo_out, 0, frames * 2u * sizeof(*stereo_out));

    if (sounds && sound_count > 0) {
        for (int i = 0; i < sound_count; i++) {
            twinkle_audio_trigger(audio, (int)(sounds[i] & 0xffu));
        }
    }

    for (int i = 0; i < TWINKLE_AUDIO_VOICES; i++) {
        TwinkleVoice *v = &audio->voices[i];
        const TwinkleSample *s = v->sample;
        if (!s) continue;
        for (uint32_t j = 0; j < frames && v->pos < s->length; j++) {
            if (s->interleaved) {
                stereo_out[2u * j] += s->pcm[2u * v->pos] / 65536.0f;
                stereo_out[2u * j + 1u] += s->pcm[2u * v->pos + 1u] / 65536.0f;
            } else {
                float value = s->pcm[v->pos] / 65536.0f;
                if (s->pan != 127) stereo_out[2u * j] += value;
                if (s->pan != 1) stereo_out[2u * j + 1u] += value;
            }
            v->fraction += s->rate ? s->rate : TWINKLE_AUDIO_RATE;
            if (v->fraction >= TWINKLE_AUDIO_RATE) {
                v->fraction -= TWINKLE_AUDIO_RATE;
                if (++v->pos == s->length) v->pos -= s->loop;
            }
        }
        if (v->pos == s->length) v->sample = NULL;
    }
    return (int)frames;
}
