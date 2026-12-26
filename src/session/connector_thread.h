// Runs a connector on its own thread, so the UI never waits for the network.
// The functions here never wait, except connector_thread_stop.
#pragma once

#include "connector.h"

typedef struct ConnectorThread ConnectorThread;

// Starts accepting requests on a listening socket, and closes it in the end.
// NULL if there is no memory or no thread. The caller then still owns the socket.
ConnectorThread *connector_thread_start(NetSocket listener, const Device *self,
                                        const CodeRules *rules);

// Ends whatever goes on, tells the other device, and ends the thread.
void connector_thread_stop(ConnectorThread *thread);

// Takes the next change of the status. False if there is none.
bool connector_thread_next(ConnectorThread *thread, ConnectorStatus *out);

// Takes the list of files that the other device wants to send. The caller then owns it.
// It comes before the status that asks for the code. If the caller is too slow, older lists are
// left out. False if there is none.
bool connector_thread_next_list(ConnectorThread *thread, FileBatch *out);

// Asks to send files. Takes over the list and leaves it empty, except when it returns false.
bool connector_thread_send_files(ConnectorThread *thread, FileBatch *batch);

// Takes the next picture of the stream that we view. The caller then frees it. If the caller is
// too slow, older pictures are left out. False if there is none.
bool connector_thread_next_picture(ConnectorThread *thread, VideoPicture *out);

// These do the same as in connector.h, a moment later. False if the thread is too far behind.
bool connector_thread_request(ConnectorThread *thread, const Device *to);
bool connector_thread_end(ConnectorThread *thread);
bool connector_thread_end_sending(ConnectorThread *thread);
bool connector_thread_end_receiving(ConnectorThread *thread);
bool connector_thread_set_quality(ConnectorThread *thread, StreamQuality quality);
bool connector_thread_share(ConnectorThread *thread, ScreenSource *screen);
bool connector_thread_end_sharing(ConnectorThread *thread);
bool connector_thread_end_viewing(ConnectorThread *thread);

// These are also false if the text does not have the length of a code.
bool connector_thread_try_code(ConnectorThread *thread, const char *digits);
bool connector_thread_try_stream_code(ConnectorThread *thread, const char *digits);
bool connector_thread_try_file_code(ConnectorThread *thread, const char *digits,
                                    const FileBatchDigest *seen, const Path *folder);
