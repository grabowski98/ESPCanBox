// GET /api/watch: the tablet car lines ("#car", "#car2", "#key") as a long-lived HTTP stream over Wi-Fi.
// Contract: docs/en/reference/panel-api.md, chapter 4. Ring and chunk logic: lib/core/watch_stream.h.
//
// Who does what:
//   main loop   : watchActive, watchGen, watchPushLine (via cmdPollCarWatch, src/console_cmds.cpp). Never waits:
//                 a line goes into the ring under a short critical section (memcpy of at most 256 bytes); a full
//                 ring drops the line (counted, announced to the client later).
//   web task    : watchHandle (the handler of GET /api/watch), watchOnSockClose (server close_fn).
//   sender task : "net_watch" (core 0, priority below the web task), drains the ring with non-blocking sends.
//   net_wifi    : watchServerStop (from httpServerStop, before httpd_stop).
//
// One client at a time: a new /api/watch closes the old one. The request is detached from the server task with
// httpd_req_async_handler_begin (ESP-IDF 5.5; the server allocates a copy of the request, about 2.5 KB of heap
// per stream, freed when the stream ends), so the panel keeps being served. Dead client: a send error, or
// nothing accepted by the socket for WATCH_STALL_MS, ends the stream and frees the connection.
//
// Internal file of src/net; the stubs below let console_cmds.cpp call it in builds without network.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "config.h"

#if NET_ENABLED
#include <esp_http_server.h>

// No byte accepted by the client for this long while data is waiting: the stream is closed.
const uint32_t WATCH_STALL_MS = 10000;
// The sender wakes at least this often (and at once when the main loop pushes a line).
const uint32_t WATCH_POLL_MS = 50;
// Sender task: stack in bytes, priority (below the web task, HTTP_TASK_PRIO = 4), core 0 (with Wi-Fi).
// The task calls conLogf (vsnprintf) and lwIP send; the headroom is shown by sys.stackWatchFree (not yet
// measured on a board, hence 4096 and not less).
const uint32_t WATCH_TASK_STACK = 4096;
const unsigned WATCH_TASK_PRIO = 3;

// Creates the lock and the sender task (once; static memory). Called by httpServerStart. false = failed
// (then /api/watch answers 503 busy, everything else works).
bool watchBegin();
// Handler of GET /api/watch (registered by apiRegisterRoutes). Login as every /api/* request (READ).
esp_err_t watchHandle(httpd_req_t* req);
// Server session close (close_fn of the server, web task): forgets the stream when its socket is closed by
// the server (LRU purge, stop), then closes the socket. Must be the only close_fn.
void watchOnSockClose(httpd_handle_t hd, int fd);
// Ends the stream before httpd_stop (net_wifi task).
void watchServerStop();

// Smallest stack headroom of the sender task since start, bytes (0 = no task). For /api/status.
uint32_t watchStackFree();

// Main loop: whether a Wi-Fi watch client is connected (the car watch producer runs for it).
bool watchActive();
// Main loop: counter of accepted clients; a change = new client, send the current lines at once.
uint32_t watchGen();
// Main loop: one whole line with '\n' (byte for byte as on USB). Never waits.
void watchPushLine(const char* line, size_t len);
#else
static inline bool watchActive() { return false; }
static inline uint32_t watchGen() { return 0; }
static inline void watchPushLine(const char*, size_t) {}
#endif
