#ifndef TWINKLE_CLI_H
#define TWINKLE_CLI_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Standard CLI options shared across all Bemani Twinkle desktop ports. */
typedef struct TwinkleDesktopOptions {
    int show_device_check;
    bool show_marquee;
    bool float_window;
    bool no_video;
    int unlock_all;
    int autoplay;
    int another_preview;
    int song_select_timeout;
    const char *program_dir;
    const char *exe_path;
    const char *sound_hdd;
    const char *video_dir;
    const char *intro_video;
    const char *backup_path;
    const char *frames_dir;
    bool smooth_notes;
    int render_scale;
    bool debug;
    int volume_percent;
} TwinkleDesktopOptions;

typedef enum TwinkleCliStatus {
    TWINKLE_CLI_OK = 0,
    TWINKLE_CLI_HELP = 1,
    TWINKLE_CLI_ERROR = -1
} TwinkleCliStatus;

/* Parse standard Twinkle desktop CLI flags from argv[1..argc-1].
 * Returns TWINKLE_CLI_OK on success, TWINKLE_CLI_HELP if -h/--help was printed,
 * or TWINKLE_CLI_ERROR on invalid/unknown flags. */
TwinkleCliStatus twinkle_cli_parse(int argc, char **argv, TwinkleDesktopOptions *opts);

/* Print canonical Twinkle desktop option help to stdout. */
void twinkle_cli_print_usage(const char *prog);

#ifdef __cplusplus
}
#endif

#endif /* TWINKLE_CLI_H */
