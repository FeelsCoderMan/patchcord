// The qualities that the user can choose for a stream.
#pragma once

#include "video_codec.h"

typedef enum {
    STREAM_QUALITY_480P,
    STREAM_QUALITY_720P,
    STREAM_QUALITY_1080P,
    STREAM_QUALITY_COUNT,
} StreamQuality;

#define STREAM_QUALITY_DEFAULT STREAM_QUALITY_1080P

// The width and height are limits. A bigger monitor is made smaller.
VideoFormat stream_quality_format(StreamQuality quality);
