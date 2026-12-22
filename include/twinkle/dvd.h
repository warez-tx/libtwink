#ifndef TWINKLE_DVD_H
#define TWINKLE_DVD_H

#ifdef __cplusplus
extern "C" {
#endif

/* Bemani Twinklele external VCD/DVD player + hardware video overlay switch.
 *
 * Retail IIDX games separate three operations:
 *   1. Seek/stage a track (StageDvdPacket1 / StageSongIoPacket)
 *   2. Start playback (StageDvdPacket4) — runs while the song title HUD fades
 *   3. Flip the hardware overlay switch (SetExpDeviceCtrlBits(2) / ClearIoLatchBits(2))
 *
 * Separating the playback clock from overlay visibility ensures song videos
 * stay frame-accurate in both Single Play (~112-frame fade) and Double Play
 * (+64-frame reveal delay), while Attract Intro Card (which seeks without
 * calling play) starts at age 0 when unblanked. */
typedef struct TwinkleDvd {
    unsigned program;
    int play_start_tick;
    int visible;
    int last_tick;
    int clock_regressions;
} TwinkleDvd;

void twinkle_dvd_reset(TwinkleDvd *dvd);

/* Stage/seek a VCD/DVD program number (1-based). Resets playback clock and hides overlay. */
void twinkle_dvd_seek(TwinkleDvd *dvd, unsigned program);

/* Start playback of the currently staged program at the next VBlank (current_tick + 1).
 * Does not enable the overlay switch. */
void twinkle_dvd_play(TwinkleDvd *dvd, int current_tick);

/* Stop playback and release the staged program (StageDvdPacket2 / StageDvdPacket3). */
void twinkle_dvd_stop(TwinkleDvd *dvd);

/* Control the external video overlay switch (expansion device control bit 2).
 * Enabling visibility while a program is staged starts the playback clock at
 * current_tick + 1 only if twinkle_dvd_play() has not already started it. */
void twinkle_dvd_set_visible(TwinkleDvd *dvd, int visible, int current_tick);

/* Query the visible video program and playback age (in VBlanks) for `current_tick`.
 * Returns 1 if video is currently visible, 0 otherwise. */
int twinkle_dvd_frame(const TwinkleDvd *dvd, int current_tick,
                    unsigned *program_out, int *age_out);

/* Same as twinkle_dvd_frame(), but tracks monotonic VBlank ticks and increments
 * `dvd->clock_regressions` if `current_tick` ever moves backwards. */
int twinkle_dvd_frame_checked(TwinkleDvd *dvd, int current_tick,
                              unsigned *program_out, int *age_out);

#ifdef __cplusplus
}
#endif

#endif /* TWINKLE_DVD_H */
