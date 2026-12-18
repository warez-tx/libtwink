#include "twinkle/movie.h"
#include "twinkle/gpu.h"
#include "twinkle/pacing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef TWINKLE_WITH_FFMPEG
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>

struct TwinkleMovie {
    char *directory;
    char *track_prefix;
    AVFormatContext *file;
    AVCodecContext *decoder;
    AVPacket *packet;
    AVFrame *frame;
    struct SwsContext *scale;
    int stream;
    int pending;
    int draining;
    int eof;
    int64_t first_pts;
    uint32_t picture[TWINKLE_SCREEN_H][TWINKLE_SCREEN_W];
};

static char *dup_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *copy = (char *)malloc(n);
    if (copy) memcpy(copy, s, n);
    return copy;
}

int twinkle_movie_supported(void) { return 1; }

TwinkleMovie *twinkle_movie_create(const char *directory, const char *track_prefix) {
    if (!directory || !track_prefix) return NULL;
    TwinkleMovie *m = (TwinkleMovie *)calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->directory = dup_str(directory);
    m->track_prefix = dup_str(track_prefix);
    m->first_pts = AV_NOPTS_VALUE;
    if (!m->directory || !m->track_prefix) {
        twinkle_movie_destroy(m);
        return NULL;
    }
    return m;
}

void twinkle_movie_close(TwinkleMovie *m) {
    if (!m) return;
    sws_freeContext(m->scale);
    m->scale = NULL;
    av_frame_free(&m->frame);
    av_packet_free(&m->packet);
    avcodec_free_context(&m->decoder);
    avformat_close_input(&m->file);
    m->first_pts = AV_NOPTS_VALUE;
    m->pending = m->draining = m->eof = 0;
}

void twinkle_movie_destroy(TwinkleMovie *m) {
    if (!m) return;
    twinkle_movie_close(m);
    free(m->directory);
    free(m->track_prefix);
    free(m);
}

static int next_frame(TwinkleMovie *m) {
    for (;;) {
        int status = avcodec_receive_frame(m->decoder, m->frame);
        if (status != AVERROR(EAGAIN)) return status;
        if (m->draining) return AVERROR_EOF;
        do {
            av_packet_unref(m->packet);
            status = av_read_frame(m->file, m->packet);
        } while (status >= 0 && m->packet->stream_index != m->stream);
        if (status < 0 && status != AVERROR_EOF) return status;
        m->draining = (status == AVERROR_EOF);
        status = avcodec_send_packet(m->decoder, m->draining ? NULL : m->packet);
        if (status < 0) return status;
    }
}

int twinkle_movie_draw(TwinkleMovie *m, int age, uint32_t *pixels) {
    if (!m || !m->decoder) return 0;
    while (!m->eof) {
        if (!m->pending) {
            int status = next_frame(m);
            if (status == AVERROR_EOF) {
                m->eof = 1;
                break; /* Hold the final picture until the game releases it. */
            }
            if (status < 0) return 0;
        }
        m->pending = 1;
        int64_t pts = m->frame->best_effort_timestamp;
        if (pts == AV_NOPTS_VALUE) return 0;
        if (m->first_pts == AV_NOPTS_VALUE) m->first_pts = pts;
        if (av_compare_ts(pts - m->first_pts, m->file->streams[m->stream]->time_base,
                          age, (AVRational){TWINKLE_VBLANK_DEN, TWINKLE_VBLANK_NUM}) > 0) {
            break;
        }
        m->scale = sws_getCachedContext(
            m->scale, m->frame->width, m->frame->height, m->frame->format,
            TWINKLE_SCREEN_W, TWINKLE_SCREEN_H, AV_PIX_FMT_RGB32,
            SWS_BILINEAR, NULL, NULL, NULL);
        uint8_t *dst[4] = { (uint8_t *)m->picture };
        int pitch[4] = { (int)sizeof(m->picture[0]) };
        if (!m->scale ||
            sws_scale(m->scale, (const uint8_t *const *)m->frame->data,
                      m->frame->linesize, 0, m->frame->height, dst, pitch) != TWINKLE_SCREEN_H) {
            return 0;
        }
        m->pending = 0;
    }
    if (m->first_pts == AV_NOPTS_VALUE) return 0;
    if (pixels) memcpy(pixels, m->picture, sizeof(m->picture));
    return 1;
}

int twinkle_movie_open(TwinkleMovie *m, unsigned program) {
    if (!m || !program) return 0;
    twinkle_movie_close(m);
    char path[4096];
    /* Physical track 01 is data; program 1 is track 02. */
    int n = snprintf(path, sizeof(path), "%s/%s%02u.mpg",
                     m->directory, m->track_prefix, program + 1u);
    if (n < 0 || (size_t)n >= sizeof(path)) return 0;
    AVDictionary *options = NULL;
    av_dict_set(&options, "protocol_whitelist", "file", 0);
    int status = avformat_open_input(&m->file, path, av_find_input_format("mpeg"), &options);
    av_dict_free(&options);
    if (status < 0 || avformat_find_stream_info(m->file, NULL) < 0) goto fail;
    const AVCodec *codec = NULL;
    m->stream = av_find_best_stream(m->file, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    if (m->stream < 0 || !codec || codec->id != AV_CODEC_ID_MPEG1VIDEO) goto fail;
    m->decoder = avcodec_alloc_context3(codec);
    if (!m->decoder ||
        avcodec_parameters_to_context(m->decoder, m->file->streams[m->stream]->codecpar) < 0) {
        goto fail;
    }
    m->decoder->max_pixels = 352 * 288;
    if (avcodec_open2(m->decoder, codec, NULL) < 0) goto fail;
    m->packet = av_packet_alloc();
    m->frame = av_frame_alloc();
    m->first_pts = AV_NOPTS_VALUE;
    m->pending = m->draining = m->eof = 0;
    if (m->packet && m->frame && twinkle_movie_draw(m, 0, NULL)) return 1;
fail:
    twinkle_movie_close(m);
    return 0;
}

#else

int twinkle_movie_supported(void) { return 0; }
TwinkleMovie *twinkle_movie_create(const char *directory, const char *track_prefix) {
    (void)directory;
    (void)track_prefix;
    return NULL;
}
void twinkle_movie_destroy(TwinkleMovie *m) { (void)m; }
int twinkle_movie_open(TwinkleMovie *m, unsigned program) { (void)m; (void)program; return 0; }
void twinkle_movie_close(TwinkleMovie *m) { (void)m; }
int twinkle_movie_draw(TwinkleMovie *m, int age, uint32_t *pixels) {
    (void)m;
    (void)age;
    (void)pixels;
    return 0;
}

#endif
