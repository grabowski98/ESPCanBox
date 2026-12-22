// CAN archive on the device: hours of bus traffic in PSRAM, downloadable from the panel (GET /api/canarchive.log).
// Format and ring: lib/core/can_archive.h. Only in the builds with network (the panel is the only way to read
// it); without network the functions below are empty and disappear at compile time.
//
// Memory: one block of ARCHIVE_MAX_BYTES (or less) from PSRAM, taken once in setup(). No PSRAM (module
// without it, or a build without PSRAM support) = archive off; everything else works as before.
// The content lives in RAM: a restart, a power loss and deep sleep (ignition off) clear it. Before deep sleep the
// newest part (up to the size of the flash partition "spiffs", 1.5 MB = about 55 min of bus traffic) is copied to
// flash (lib/core/archive_save.h), one sector per main loop pass; the copy stays until the next one and is
// downloaded with GET /api/canarchive.log?saved=1. A copy is made only after at least 2 min of bus traffic, so a
// short wake-up does not replace the copy of a drive. Measured on the bench board (19.12.2026, 383 blocks): 4.9 s
// onto erased sectors, 9.5 s over a previous copy, longest step (erase + write of one sector) 24 ms.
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

// Copy to flash before sleep (src/sleep_ctrl.cpp). Called on every pass once the device decided to sleep:
// true = sleep may go on (copy done, failed, not needed, no partition, or ARCHIVE_SAVE_MAX_MS passed);
// false = one more sector was written, call again on the next pass.
bool archiveSaveBeforeSleep(uint32_t nowMs);
// The car woke up while the device was getting ready to sleep: a copy in progress stops (the old copy is already
// erased; the next sleep makes a new one). Cheap when nothing is running: called on every active pass.
void archiveSaveAbort();
// Console "archive save" (bench, measurement): starts a copy now, one sector per loop pass (archiveLoop).
bool archiveSaveManual(uint32_t nowMs);
void archiveLoop(uint32_t nowMs);
// true = that copy is running (the transmit gate refuses with FLASH_BUSY until it ends).
bool archiveManualBusy();
// Console "archive": archive, partition, last copy (time, blocks, longest step) and the copy on flash.
void archivePrintStatus();

const uint32_t ARCHIVE_SAVE_MAX_MS = 90000;   // longest copy before sleep; then the device sleeps anyway

#else

static inline bool archiveBegin(uint32_t) { return false; }
static inline void archiveOnFrame(const CanFrame&, uint32_t) {}
static inline bool archiveSnapshotDue(uint32_t) { return false; }
static inline void archiveSnapshot(uint32_t, uint32_t, uint32_t) {}
static inline bool archiveSaveBeforeSleep(uint32_t) { return true; }
static inline void archiveSaveAbort() {}
static inline bool archiveSaveManual(uint32_t) { return false; }
static inline void archiveLoop(uint32_t) {}
static inline bool archiveManualBusy() { return false; }
static inline void archivePrintStatus() {}

#endif
