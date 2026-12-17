// CAN archive on the device: hours of bus traffic in PSRAM, downloadable from the panel (GET /api/canarchive.log).
// Format and ring: lib/core/can_archive.h. Only in the builds with network (the panel is the only way to read
// it); without network the functions below are empty and disappear at compile time.
//
// Memory: one block of ARCHIVE_MAX_BYTES (or less) from PSRAM, taken once in setup(). No PSRAM (module
// without it, or a build without PSRAM support) = archive off; everything else works as before.
// The content lives in RAM: a restart, a power loss and deep sleep (ignition off) clear it. Copying it to flash
// before sleep is a later step (BUGFIX 35, step 1b).
//
// Main loop cost per frame: a lookup in a 128-entry table, a compare of up to 8 bytes and, for about 17 % of the
// frames (changes), a copy of up to 12 bytes into PSRAM. Never waits, takes no lock.
#pragma once
#include <stdint.h>

#include "can_frame.h"
#include "config.h"

#if NET_ENABLED

#include <esp_http_server.h>

const uint32_t ARCHIVE_MAX_BYTES = 6u * 1024u * 1024u;   // about 3.5 h at 218 frames/s (test_host/can_archive.cpp)
const uint32_t ARCHIVE_PSRAM_RESERVE = 1024u * 1024u;    // left free for Wi-Fi and lwIP buffers in PSRAM
// Blocks per response of GET /api/canarchive.log: 32 x 4 KB = up to about 400 kB of text, well inside the send
// deadline (HTTP_SEND_DEADLINE_MS, 20 s) down to about 20 kB/s; the panel asks page after page.
const uint32_t ARCHIVE_PAGE_BLOCKS = 32;

// setup(): takes the memory. false = archive off (no PSRAM or too little); the reason goes to the console.
bool archiveBegin(uint32_t nowMs);
// handleFrame(): every frame FROM THE BUS (not the ones pasted from the panel or the console).
void archiveOnFrame(const CanFrame& f, uint32_t nowMs);
// loop(): true when a snapshot is due; then main.cpp reads the controller counters and calls archiveSnapshot.
bool archiveSnapshotDue(uint32_t nowMs);
void archiveSnapshot(uint32_t nowMs, uint32_t received, uint32_t lost);
// Handler of GET /api/canarchive.log (registered by apiRegisterRoutes; web server task). Login as every /api/*
// request (READ). One page of the ring as text lines (lib/core/can_archive.h formatRecord): ?from=N = the first
// block (0 or none = the oldest, with the file header line), up to ARCHIVE_PAGE_BLOCKS blocks. Headers
// X-Archive-Next (the block to ask for next) and X-Archive-Head (the block being written); the download is
// complete when Next > Head of the first page. VIN frames masked unless ?mask=0. 503 "no_archive" = archive off.
esp_err_t archiveHandle(httpd_req_t* req);

#else

static inline bool archiveBegin(uint32_t) { return false; }
static inline void archiveOnFrame(const CanFrame&, uint32_t) {}
static inline bool archiveSnapshotDue(uint32_t) { return false; }
static inline void archiveSnapshot(uint32_t, uint32_t, uint32_t) {}

#endif
