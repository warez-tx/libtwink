#include "twinkle/cli.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void twinkle_cli_print_usage(const char *prog) {
    printf(
        "usage: %s [options]\n"
        "\n"
        "options:\n"
        "  -h, --help                     Show this help message and exit\n"
        "  --marquee                      Show the 9-column 14-segment LED marquee (off by default)\n"
        "  --float                        Keep the game window floating on top (off by default)\n"
        "  --debug                        Open a separate live state inspector (where supported)\n"
        "  --autoplay, --perfect-great    Autoplay notes during Stage Gameplay\n"
        "  --unlock-all                   Unlock all songs and courses\n"
        "  --another-preview              Enable Another chart preview (where supported)\n"
        "  --show-device-check            Show simulated boot device check before attract\n"
        "  --song-select-timeout SECONDS  Paid song selection timeout (1-3600 seconds)\n"
        "  --video-dir DIR                Extracted Video CD tracks directory\n"
        "  --no-video                     Disable Video CD playback\n"
        "  --intro-video FILE             Override intro video MPEG track\n"
        "  --sound-hdd FILE               Sound HDD image (.img)\n"
        "  --volume PERCENT               Desktop audio volume (0-100, default 100)\n"
        "  --backup FILE                  Backup RAM file path\n"
        "  --frames DIR                   Save screen snapshots as BMPs\n"
        "  --smooth-notes                 Draw notes between game ticks at the display refresh rate\n"
        "  --render-scale N               Render N output rows per cabinet line (1-8, default 4 with --smooth-notes)\n"
        "  --program DIR                  Extracted program CD directory\n"
        "  --exe FILE                     Direct FIREBALL.EXE path\n",
        prog && prog[0] ? prog : "./run");
}

TwinkleCliStatus twinkle_cli_parse(int argc, char **argv, TwinkleDesktopOptions *opts) {
    if (!opts) return TWINKLE_CLI_ERROR;
    memset(opts, 0, sizeof(*opts));
    opts->volume_percent = 100;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            twinkle_cli_print_usage(argc > 0 ? argv[0] : "./run");
            return TWINKLE_CLI_HELP;
        } else if (strcmp(arg, "--show-device-check") == 0) {
            opts->show_device_check = 1;
        } else if (strcmp(arg, "--marquee") == 0) {
            opts->show_marquee = true;
        } else if (strcmp(arg, "--float") == 0) {
            opts->float_window = true;
        } else if (strcmp(arg, "--debug") == 0) {
            opts->debug = true;
        } else if (strcmp(arg, "--no-video") == 0) {
            opts->no_video = true;
            opts->video_dir = NULL;
        } else if (strcmp(arg, "--unlock-all") == 0) {
            opts->unlock_all = 1;
        } else if (strcmp(arg, "--another-preview") == 0) {
            opts->another_preview = 1;
        } else if (strcmp(arg, "--autoplay") == 0 ||
                   strcmp(arg, "--perfect-great") == 0) {
            opts->autoplay = 1;
        } else if (strcmp(arg, "--song-select-timeout") == 0) {
            char *end = NULL;
            const char *value = (i + 1 < argc) ? argv[++i] : "";
            long seconds = strtol(value, &end, 10);
            if (!value[0] || seconds < 1 || seconds > 3600 || (end && *end)) {
                fprintf(stderr, "--song-select-timeout expects 1 to 3600 seconds\n");
                return TWINKLE_CLI_ERROR;
            }
            opts->song_select_timeout = (int)seconds;
        } else if (strcmp(arg, "--program") == 0 && i + 1 < argc) {
            opts->program_dir = argv[++i];
        } else if (strcmp(arg, "--exe") == 0 && i + 1 < argc) {
            opts->exe_path = argv[++i];
        } else if (strcmp(arg, "--sound-hdd") == 0 && i + 1 < argc) {
            opts->sound_hdd = argv[++i];
        } else if (strcmp(arg, "--volume") == 0) {
            const char *value = (i + 1 < argc) ? argv[++i] : "";
            char *end = NULL;
            long percent = strtol(value, &end, 10);
            if (end == value || *end || percent < 0 || percent > 100) {
                fprintf(stderr, "--volume expects an integer from 0 to 100\n");
                return TWINKLE_CLI_ERROR;
            }
            opts->volume_percent = (int)percent;
        } else if (strcmp(arg, "--video-dir") == 0 && i + 1 < argc) {
            opts->video_dir = argv[++i];
            opts->no_video = false;
        } else if (strcmp(arg, "--intro-video") == 0 && i + 1 < argc) {
            opts->intro_video = argv[++i];
        } else if (strcmp(arg, "--backup") == 0 && i + 1 < argc) {
            opts->backup_path = argv[++i];
        } else if (strcmp(arg, "--smooth-notes") == 0) {
            opts->smooth_notes = true;
        } else if (strcmp(arg, "--render-scale") == 0) {
            const char *value = (i + 1 < argc) ? argv[++i] : "";
            char *end = NULL;
            long scale = strtol(value, &end, 10);
            if (!*value || *end || scale < 1 || scale > 8) {
                fprintf(stderr, "--render-scale expects 1 to 8\n");
                return TWINKLE_CLI_ERROR;
            }
            opts->render_scale = (int)scale;
        } else if (strcmp(arg, "--frames") == 0 && i + 1 < argc) {
            opts->frames_dir = argv[++i];
        } else {
            fprintf(stderr, "Unknown or incomplete option: %s\n", arg);
            return TWINKLE_CLI_ERROR;
        }
    }
    if (opts->smooth_notes && !opts->render_scale) opts->render_scale = 4;
    return TWINKLE_CLI_OK;
}
