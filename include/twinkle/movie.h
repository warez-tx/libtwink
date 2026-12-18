#ifndef TWINKLE_MOVIE_H
#define TWINKLE_MOVIE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* MPEG-1 VCD/DVD video decoder (optional FFmpeg backend via TWINKLE_WITH_FFMPEG).
 * The Bemani Twinklele sound HDD owns audio; this decoder outputs video frames only. */
typedef struct TwinkleMovie TwinkleMovie;

/* Returns 1 if compiled with FFmpeg support, 0 otherwise. */
int twinkle_movie_supported(void);

/* Create/destroy a decoder bound to `directory` and `track_prefix`
 * (e.g. "gc992-jaa04" -> "<directory>/gc992-jaa04<program+1:02u>.mpg"). */
TwinkleMovie *twinkle_movie_create(const char *directory, const char *track_prefix);
void twinkle_movie_destroy(TwinkleMovie *movie);

/* Open/close a 1-based VCD/DVD program number (physical track = program + 1). */
int twinkle_movie_open(TwinkleMovie *movie, unsigned program);
void twinkle_movie_close(TwinkleMovie *movie);

/* Decode and scale the picture for VBlank `age` into `pixels` (640x240 ARGB8888).
 * Returns 1 on success, 0 on error. */
int twinkle_movie_draw(TwinkleMovie *movie, int age, uint32_t *pixels);

#ifdef __cplusplus
}
#endif

#endif /* TWINKLE_MOVIE_H */
