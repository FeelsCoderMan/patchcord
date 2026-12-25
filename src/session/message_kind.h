// What the messages on a connection mean. All kinds are listed here, so that none is used twice.
#pragma once

#include "connection.h"

typedef enum {
    // From the device that wants to send files.
    MESSAGE_FILE_ENTRY = CONNECTION_FIRST_KIND, // One file of the list.
    MESSAGE_FILE_ASK,                           // The list is complete, and a code is shown.
    MESSAGE_FILE_APPROVED,
    MESSAGE_FILE_REFUSED, // The code was wrong, or it no longer works.
    MESSAGE_FILE_CANCEL,
    MESSAGE_FILE_DATA,
    MESSAGE_FILE_END,     // The checksum of a file that was sent completely.
    MESSAGE_FILE_SKIPPED, // This file cannot be read. The next one follows.
    // From the device that would receive them.
    MESSAGE_FILE_TRY, // The code that its user typed.
    MESSAGE_FILE_REJECT,
    MESSAGE_FILE_SAVED,  // The last file arrived. Tells how many failed.
    MESSAGE_FILE_FAILED, // Files cannot be saved there.
    // From the device that shares its screen.
    MESSAGE_STREAM_ASK, // A code is shown.
    MESSAGE_STREAM_APPROVED,
    MESSAGE_STREAM_REFUSED, // The code was wrong, or it no longer works.
    MESSAGE_STREAM_CANCEL,
    MESSAGE_VIDEO_START, // The size of the next frame, and whether it is a key frame.
    MESSAGE_VIDEO_DATA,
    // From the device with the viewer.
    MESSAGE_STREAM_TRY, // The code that its user typed.
    MESSAGE_STREAM_REJECT,
    MESSAGE_VIDEO_SEEN, // It is done with a frame. Tells whether it needs a key frame.
} MessageKind;
