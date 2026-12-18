#ifndef TWINK_MOVIE_H
#define TWINK_MOVIE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* MPEG-1 VCD/DVD video decoder (optional FFmpeg backend via TWINK_WITH_FFMPEG).
 * The Bemani Twinkle sound HDD owns audio; this decoder outputs video frames only. */
typedef struct TwinkMovie TwinkMovie;

/* Returns 1 if compiled with FFmpeg support, 0 otherwise. */
int twink_movie_supported(void);

/* Create/destroy a decoder bound to `directory` and `track_prefix`
 * (e.g. "gc992-jaa04" -> "<directory>/gc992-jaa04<program+1:02u>.mpg"). */
TwinkMovie *twink_movie_create(const char *directory, const char *track_prefix);
void twink_movie_destroy(TwinkMovie *movie);

/* Open/close a 1-based VCD/DVD program number (physical track = program + 1). */
int twink_movie_open(TwinkMovie *movie, unsigned program);
void twink_movie_close(TwinkMovie *movie);

/* Decode and scale the picture for VBlank `age` into `pixels` (640x240 ARGB8888).
 * Returns 1 on success, 0 on error. */
int twink_movie_draw(TwinkMovie *movie, int age, uint32_t *pixels);

#ifdef __cplusplus
}
#endif

#endif /* TWINK_MOVIE_H */
