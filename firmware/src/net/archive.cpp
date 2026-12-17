// CAN archive on the device: description in archive.h, format in lib/core/can_archive.h.
//
// Tasks: archiveBegin (setup), archiveOnFrame / archiveSnapshot* (main loop) write; archiveHandle (web server
// task, GET /api/canarchive.log) reads with canarch::Writer::copyBlock, which takes no lock and never makes
// the main loop wait.
#include "config.h"

#if NET_ENABLED

#include <stdio.h>
#include <string.h>

#include <esp_heap_caps.h>

#include "archive.h"
#include "can_archive.h"
#include "console.h"
#include "diag_types.h"       // isVinFrameId: the same masked IDs as /api/trace.log
#include "fw_variant.h"
#include "http_server.h"
#include "version.h"

static canarch::Writer s_writer;
static uint8_t* s_mem = nullptr;
static uint32_t s_startMs = 0;              // when the archive started (device clock)

bool archiveBegin(uint32_t nowMs) {
    if (s_writer.on()) return true;
    const size_t freePs = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    const size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    size_t want = 0;
    if (freePs > ARCHIVE_PSRAM_RESERVE) want = freePs - ARCHIVE_PSRAM_RESERVE;
    if (want > largest) want = largest;
    if (want > ARCHIVE_MAX_BYTES) want = ARCHIVE_MAX_BYTES;
    want -= want % canarch::BLOCK_SIZE;
    if (want < canarch::MIN_BLOCKS * canarch::BLOCK_SIZE) {
        conPrintf("# CAN archive: off (PSRAM free %u B)\n", (unsigned)freePs);
        return false;
    }
    s_mem = (uint8_t*)heap_caps_malloc(want, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_mem == nullptr || !s_writer.begin(s_mem, want, nowMs)) {
        conPrintf("# CAN archive: off (no memory for %u B)\n", (unsigned)want);
        return false;
    }
    s_startMs = nowMs;
    conPrintf("# CAN archive: %u KB in PSRAM (changes of data; 6 MB hold about 3.5 h at 218 frames/s)\n",
              (unsigned)(want / 1024));
    return true;
}

void archiveOnFrame(const CanFrame& f, uint32_t nowMs) { s_writer.onFrame(f, nowMs); }

bool archiveSnapshotDue(uint32_t nowMs) { return s_writer.snapshotDue(nowMs); }

void archiveSnapshot(uint32_t nowMs, uint32_t received, uint32_t lost) { s_writer.poll(nowMs, received, lost); }

// ---------- GET /api/canarchive.log (web server task only) ----------

static uint8_t s_block[canarch::BLOCK_SIZE];   // copy of one block (single web task: no lock)

static bool sendChunk(httpd_req_t* req, size_t& fill) {
    if (fill == 0) return true;
    esp_err_t e = httpd_resp_send_chunk(req, httpBuf(), (ssize_t)fill);
    fill = 0;
    vTaskDelay(1);                          // yield the processor (core 0 idle task watchdog)
    return e == ESP_OK;
}

esp_err_t archiveHandle(httpd_req_t* req) {
    esp_err_t ret = ESP_OK;
    if (!httpRequireAuth(req, ret, HttpAccess::READ)) return ret;
    if (!s_writer.on()) return httpSendError(req, HttpStatus::UNAVAILABLE, "no_archive");
    bool mask = true;                       // VIN masking enabled by default (as /api/trace.log)
    {
        char v[4];
        if (httpQueryValue(req, "mask", v, sizeof(v)) && strcmp(v, "0") == 0) mask = false;
    }
    uint32_t from = 0;
    bool present = false;
    if (!httpQueryU32(req, "from", from, present) && present) {
        return httpSendError(req, HttpStatus::BAD_REQUEST, "bad_request", "from");
    }
    if (!present) from = 0;
    // One page = at most ARCHIVE_PAGE_BLOCKS blocks, so that one response stays far below the send deadline
    // (HTTP_SEND_DEADLINE_MS) and the panel's other requests get the server task between pages.
    const uint32_t head = s_writer.headSeq();
    const uint32_t oldest = s_writer.oldestSeq();
    uint32_t seq = from < oldest ? oldest : from;
    const uint32_t lostBefore = (present && from != 0 && from < oldest) ? oldest - from : 0;
    uint32_t last = seq + ARCHIVE_PAGE_BLOCKS - 1;
    if (last > head) last = head;
    const uint32_t next = seq > head ? seq : last + 1;
    // Header values must live until the headers are sent (first chunk): static, single web task.
    static char hNext[12], hHead[12];
    snprintf(hNext, sizeof(hNext), "%lu", (unsigned long)next);
    snprintf(hHead, sizeof(hHead), "%lu", (unsigned long)head);

    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Disposition", "attachment; filename=\"" PROJECT_SLUG "_can_archive.log\"");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(req, "X-Archive-Next", hNext);
    httpd_resp_set_hdr(req, "X-Archive-Head", hHead);

    char* out = httpBuf();
    size_t fill = 0;
    int w;
    if (from == 0) {                        // first page: the file header
        const FwIdent& id = fwIdent();
        w = snprintf(out, HTTP_BUF_SIZE,
                     "# %.*s %.*s %s; CAN archive: a frame only when its data change, every 10 s a snapshot of all IDs;"
                     " time in seconds since the device started; archive since %lu.%03lu s%s\n",
                     (int)strnlen(id.product, sizeof(id.product)), id.product,
                     (int)strnlen(id.version, sizeof(id.version)), id.version, fwModeName(id.mode),
                     (unsigned long)(s_startMs / 1000), (unsigned long)(s_startMs % 1000),
                     oldest > 1 ? "; the oldest part was overwritten" : "");
        if (w > 0) fill = (size_t)w;
    }

    // From here every error ends with the connection dropped (the headers may already have gone out).
    uint32_t lostBlocks = lostBefore;
    for (; seq != 0 && seq <= last; seq++) {
        if (httpStopRequested()) return ESP_FAIL;
        const uint32_t n = s_writer.copyBlock(seq, s_block);
        canarch::BlockReader rd;
        if (n == 0 || !rd.begin(s_block, n)) {
            lostBlocks++;                   // overwritten while downloading (the ring went round)
            continue;
        }
        if (lostBlocks) {
            if (HTTP_BUF_SIZE - fill < canarch::TEXT_LINE_MAX && !sendChunk(req, fill)) return ESP_FAIL;
            w = snprintf(out + fill, HTTP_BUF_SIZE - fill, "# lost %lu blocks (overwritten during the download)\n",
                         (unsigned long)lostBlocks);
            if (w > 0) fill += (size_t)w;
            lostBlocks = 0;
        }
        canarch::Record r;
        while (rd.next(r)) {
            if (HTTP_BUF_SIZE - fill < canarch::TEXT_LINE_MAX && !sendChunk(req, fill)) return ESP_FAIL;
            fill += canarch::formatRecord(r, mask && r.len <= 8 && isVinFrameId(r.id), out + fill, HTTP_BUF_SIZE - fill);
        }
    }
    if (lostBlocks && HTTP_BUF_SIZE - fill >= canarch::TEXT_LINE_MAX) {
        w = snprintf(out + fill, HTTP_BUF_SIZE - fill, "# lost %lu blocks (overwritten during the download)\n",
                     (unsigned long)lostBlocks);
        if (w > 0) fill += (size_t)w;
    }
    if (!sendChunk(req, fill)) return ESP_FAIL;
    return httpd_resp_send_chunk(req, nullptr, 0);
}

#endif  // NET_ENABLED
