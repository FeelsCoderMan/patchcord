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

// These do the same as in connector.h, a moment later. False if the thread is too far behind.
bool connector_thread_request(ConnectorThread *thread, const Device *to);
bool connector_thread_end(ConnectorThread *thread);

// Also false if the text does not have the length of a code.
bool connector_thread_try_code(ConnectorThread *thread, const char *digits);
