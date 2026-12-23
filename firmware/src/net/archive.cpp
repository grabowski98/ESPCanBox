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
#include <esp_partition.h>
#include <esp_timer.h>

#include "archive.h"
#include "archive_save.h"
#include "can_archive.h"
#include "console.h"
#include "diag_types.h"       // isVinFrameId: the same masked IDs as /api/trace.log
#include "fw_variant.h"
#include "http_server.h"
#include "version.h"

static canarch::Writer s_writer;
static uint8_t* s_mem = nullptr;
static uint32_t s_startMs = 0;              // when the archive started (device clock)
static bool flashReady();                   // copy on flash, below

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
    flashReady();                           // look up the partition here, before the web task may need it
    conPrintf("# CAN archive: %u KB in PSRAM (changes of data; 6 MB hold about 3.5 h at 218 frames/s)\n",
              (unsigned)(want / 1024));
    return true;
}

// Bus time of this run for the save rule (archive_save.h shouldSave).
static bool s_haveFrames = false;
static uint32_t s_firstFrameMs = 0, s_lastFrameMs = 0;

void archiveOnFrame(const CanFrame& f, uint32_t nowMs) {
    s_writer.onFrame(f, nowMs);
    if (!s_haveFrames) {
        s_haveFrames = true;
        s_firstFrameMs = nowMs;
    }
    s_lastFrameMs = nowMs;
}

bool archiveSnapshotDue(uint32_t nowMs) { return s_writer.snapshotDue(nowMs); }

void archiveSnapshot(uint32_t nowMs, uint32_t received, uint32_t lost) { s_writer.poll(nowMs, received, lost); }

// ---------- copy on flash (main loop only, except s_saving read by the web task) ----------

// The data partition "spiffs" of the default partition table (1.5 MB at 0x670000 on the 16 MB boards); nothing else
// in this firmware uses it. Raw sectors, no file system.
class PartFlash : public canarch::Flash {
public:
    const esp_partition_t* part = nullptr;
    uint32_t sectors() const override { return part ? (uint32_t)(part->size / canarch::BLOCK_SIZE) : 0; }
    bool erase(uint32_t s) override {
        return esp_partition_erase_range(part, (size_t)s * canarch::BLOCK_SIZE, canarch::BLOCK_SIZE) == ESP_OK;
    }
    bool write(uint32_t s, const uint8_t* d, uint32_t len) override {
        return esp_partition_write(part, (size_t)s * canarch::BLOCK_SIZE, d, len) == ESP_OK;
    }
    bool read(uint32_t s, uint32_t off, uint8_t* out, uint32_t len) const override {
        return esp_partition_read(part, (size_t)s * canarch::BLOCK_SIZE + off, out, len) == ESP_OK;
    }
};

static PartFlash s_flash;
static bool s_flashLooked = false;
static canarch::Saver s_saver;
static uint8_t s_saveBuf[canarch::BLOCK_SIZE];   // internal RAM: a flash write cannot read from PSRAM-cached memory safely
static volatile uint32_t s_saveGen = 0;          // grows with every copy started; a download notices a new copy
static volatile bool s_saving = false;           // the web task does not read the copy while it is rewritten
static bool s_manual = false;                    // started by "archive save"
static bool s_sleepDone = false;                 // decided for this sleep attempt (copy done, failed or not needed)
static uint32_t s_saveStartMs = 0;
// Last copy, for "archive": result, time, blocks, longest step (erase + write of one sector).
static const char* s_lastResult = "none since start";
static uint32_t s_lastMs = 0, s_lastBlocks = 0, s_lastMaxStepUs = 0, s_maxStepUs = 0;

static bool flashReady() {
    if (!s_flashLooked) {
        s_flashLooked = true;
        s_flash.part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
    }
    return s_flash.sectors() >= 2;
}

static bool saveStart(uint32_t nowMs) {
    if (!s_writer.on() || !flashReady()) return false;
    canarch::SaveInfo info;
    info.startMs = s_startMs;
    info.savedMs = nowMs;
    info.firstFrameMs = s_firstFrameMs;
    info.lastFrameMs = s_lastFrameMs;
    const FwIdent& id = fwIdent();
    memcpy(info.version, id.version, sizeof(info.version) < sizeof(id.version) ? sizeof(info.version) : sizeof(id.version));
    s_saver.reset();
    if (!s_saver.start(s_writer, s_flash, info)) return false;
    s_saveGen = s_saveGen + 1;
    s_saving = true;
    s_saveStartMs = nowMs;
    s_maxStepUs = 0;
    return true;
}

static void saveFinish(const char* result, uint32_t nowMs) {
    s_saving = false;
    s_lastResult = result;
    s_lastMs = nowMs - s_saveStartMs;
    s_lastBlocks = s_saver.info().count;
    s_lastMaxStepUs = s_maxStepUs;
    conPrintf("# CAN archive copy to flash: %s, %lu blocks in %lu ms, longest step %lu ms\n", result,
              (unsigned long)s_lastBlocks, (unsigned long)s_lastMs, (unsigned long)(s_lastMaxStepUs / 1000));
}

// One sector; true = the copy ended (done or failed).
static bool saveStep(uint32_t nowMs) {
    const int64_t t0 = esp_timer_get_time();
    const canarch::Saver::State st = s_saver.step(s_writer, s_flash, s_saveBuf);
    const uint32_t us = (uint32_t)(esp_timer_get_time() - t0);
    if (us > s_maxStepUs) s_maxStepUs = us;
    if (st == canarch::Saver::State::DONE) {
        saveFinish("done", nowMs);
        return true;
    }
    if (st != canarch::Saver::State::BUSY) {
        saveFinish("FAILED (flash error)", nowMs);
        return true;
    }
    return false;
}

bool archiveSaveBeforeSleep(uint32_t nowMs) {
    if (s_sleepDone) return true;
    if (s_saving && s_manual) return false;        // a bench copy still running: finish it first (archiveLoop)
    if (!s_saving) {
        if (!canarch::shouldSave(s_haveFrames, s_firstFrameMs, s_lastFrameMs)) {
            s_sleepDone = true;                    // under 2 min of bus traffic: keep the copy of the last drive
            return true;
        }
        if (!saveStart(nowMs)) {
            s_sleepDone = true;
            return true;
        }
        s_manual = false;
        conPrintf("# CAN archive: copying %lu blocks to flash before sleep\n", (unsigned long)s_saver.info().count);
    }
    if ((uint32_t)(nowMs - s_saveStartMs) >= ARCHIVE_SAVE_MAX_MS) {
        s_saver.cancel();
        saveFinish("stopped (too long), no copy", nowMs);
        s_sleepDone = true;
        return true;
    }
    if (saveStep(nowMs)) s_sleepDone = true;
    return s_sleepDone;
}

void archiveSaveAbort() {
    s_sleepDone = false;
    if (!s_saving || s_manual) return;
    s_saver.cancel();
    saveFinish("interrupted (the car woke up), no copy", millis());
}

bool archiveSaveManual(uint32_t nowMs) {
    if (s_saving) return false;
    if (!saveStart(nowMs)) return false;
    s_manual = true;
    return true;
}

void archiveLoop(uint32_t nowMs) {
    if (s_saving && s_manual && saveStep(nowMs)) s_manual = false;
}

bool archiveManualBusy() { return s_saving && s_manual; }

void archivePrintStatus() {
    if (!s_writer.on()) {
        conPrintln("[archive] off (no PSRAM)");
    } else {
        conPrintf("[archive] PSRAM %lu blocks, newest %lu, oldest %lu; frames written %lu, unchanged %lu\n",
                  (unsigned long)s_writer.blocks(), (unsigned long)s_writer.headSeq(), (unsigned long)s_writer.oldestSeq(),
                  (unsigned long)s_writer.written(), (unsigned long)s_writer.skipped());
    }
    if (!flashReady()) {
        conPrintln("[archive] flash copy: off (no \"spiffs\" data partition)");
        return;
    }
    conPrintf("[archive] flash partition %lu KB at 0x%lx: up to %lu blocks; bus time this run %lu s\n",
              (unsigned long)(s_flash.part->size / 1024), (unsigned long)s_flash.part->address,
              (unsigned long)(s_flash.sectors() - 1),
              (unsigned long)(s_haveFrames ? (s_lastFrameMs - s_firstFrameMs) / 1000 : 0));
    if (s_saving) {
        conPrintf("[archive] copy running: step %lu of %lu\n", (unsigned long)s_saver.done(), (unsigned long)s_saver.total());
    }
    conPrintf("[archive] last copy: %s; %lu blocks, %lu ms, longest step %lu ms\n", s_lastResult,
              (unsigned long)s_lastBlocks, (unsigned long)s_lastMs, (unsigned long)(s_lastMaxStepUs / 1000));
    canarch::SavedSource saved;
    if (!s_saving && saved.open(s_flash)) {
        const canarch::SaveInfo& i = saved.info();
        conPrintf("[archive] copy on flash: %lu blocks, made by %.*s at %lu s of its run (bus %lu..%lu s)\n",
                  (unsigned long)i.count, (int)strnlen(i.version, sizeof(i.version)), i.version,
                  (unsigned long)(i.savedMs / 1000), (unsigned long)(i.firstFrameMs / 1000),
                  (unsigned long)(i.lastFrameMs / 1000));
    } else if (!s_saving) {
        conPrintln("[archive] copy on flash: none");
    }
}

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
    // ?saved=1: the copy made on flash before the last sleep (archive_save.h) instead of the live archive.
    bool saved = false;
    {
        char v[4];
        if (httpQueryValue(req, "saved", v, sizeof(v)) && strcmp(v, "1") == 0) saved = true;
    }
    static canarch::SavedSource s_savedSrc;   // web task only
    const uint32_t saveGen = s_saveGen;       // before open(): a copy started later changes it
    const canarch::BlockSource* src = &s_writer;
    if (saved) {
        if (s_saving) return httpSendError(req, HttpStatus::UNAVAILABLE, "saving");
        if (!s_flash.part || !s_savedSrc.open(s_flash)) return httpSendError(req, HttpStatus::UNAVAILABLE, "no_saved");
        src = &s_savedSrc;
    } else if (!s_writer.on()) {
        return httpSendError(req, HttpStatus::UNAVAILABLE, "no_archive");
    }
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
    const uint32_t head = src->headSeq();
    const uint32_t oldest = src->oldestSeq();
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
    httpd_resp_set_hdr(req, "Content-Disposition", saved ? "attachment; filename=\"" PROJECT_SLUG "_can_archive_saved.log\""
                                                         : "attachment; filename=\"" PROJECT_SLUG "_can_archive.log\"");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(req, "X-Archive-Next", hNext);
    httpd_resp_set_hdr(req, "X-Archive-Head", hHead);

    char* out = httpBuf();
    size_t fill = 0;
    int w;
    if (from == 0 && saved) {               // first page of the copy: who made it and when (clock of that run)
        const canarch::SaveInfo& i = s_savedSrc.info();
        w = snprintf(out, HTTP_BUF_SIZE,
                     "# CAN archive copy saved to flash before sleep by firmware %.*s, %lu blocks; time in seconds since"
                     " the device started in THAT run (bus %lu.%03lu..%lu.%03lu s, copy at %lu.%03lu s)%s\n",
                     (int)strnlen(i.version, sizeof(i.version)), i.version, (unsigned long)i.count,
                     (unsigned long)(i.firstFrameMs / 1000), (unsigned long)(i.firstFrameMs % 1000),
                     (unsigned long)(i.lastFrameMs / 1000), (unsigned long)(i.lastFrameMs % 1000),
                     (unsigned long)(i.savedMs / 1000), (unsigned long)(i.savedMs % 1000),
                     i.firstSeq > 1 ? "; only the newest part of that run's archive" : "");
        if (w > 0) fill = (size_t)w;
    } else if (from == 0) {                 // first page: the file header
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
        // A new copy started (or started and finished) while this page was being sent: the sectors are being
        // rewritten, old and new blocks would mix in one file. Drop the connection; the client asks again.
        if (saved && (s_saving || s_saveGen != saveGen)) return ESP_FAIL;
        const uint32_t n = src->copyBlock(seq, s_block);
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
