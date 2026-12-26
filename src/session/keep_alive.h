// Shows the other device that we are still there while a file takes long to open, read or save.
// A file on a sleeping disk or in the cloud can take longer than CONNECTION_TIMEOUT_MS.
#pragma once

#include "connection.h"

typedef struct KeepAlive KeepAlive;

// Starts a thread that helps one other thread. NULL if there is no memory or no thread.
KeepAlive *keep_alive_start(void);
void keep_alive_stop(KeepAlive *keep_alive);

// Put these around work with files. In between, only the helper may use the connection. They do
// nothing if the connection has no helper.
void keep_alive_begin(Connection *connection);
void keep_alive_end(Connection *connection);
