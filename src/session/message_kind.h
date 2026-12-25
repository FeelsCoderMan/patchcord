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
    // From the device that would receive them.
    MESSAGE_FILE_TRY, // The code that its user typed.
    MESSAGE_FILE_REJECT,
} MessageKind;
