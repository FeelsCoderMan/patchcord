#include "stream_quality.h"

// 60 pictures per second would leave 16 ms for each one. Making a bigger monitor smaller and
// encoding it takes about 25 ms on a laptop.
#define FPS 30

VideoFormat stream_quality_format(StreamQuality quality)
{
    static const VideoFormat FORMATS[STREAM_QUALITY_COUNT] = {
        [STREAM_QUALITY_480P] = {854, 480, FPS, 2000},
        [STREAM_QUALITY_720P] = {1280, 720, FPS, 4000},
        [STREAM_QUALITY_1080P] = {1920, 1080, FPS, 8000},
    };
    return FORMATS[quality];
}
