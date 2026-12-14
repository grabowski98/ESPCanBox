// GET /api/watch: live car lines over Wi-Fi (description and task rules: http_watch.h).
#include "config.h"

#if NET_ENABLED

#include <errno.h>
#include <string.h>

#include <Arduino.h>          // millis
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <unistd.h>           // close
#include <lwip/sockets.h>     // send, setsockopt, TCP_NODELAY

#include "console.h"          // conLogf (panel log only, never USB)
#include "diag_hub.h"         // diagTouchClient
#include "http_server.h"
#include "http_watch.h"
#include "watch_stream.h"     // lib/core: LineRing, ChunkSender

// ---------- ring: main loop (producer) and sender task (consumer) ----------
// Critical section, not a mutex: the main loop must never wait. Inside only memcpy of one line (push) or of
// at most CHUNK_DATA_MAX bytes (popLines).
static watchstream::LineRing s_ring;
static portMUX_TYPE s_ringMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool s_active = false;      // a stream is open (the producer runs for it)
static volatile uint32_t s_gen = 0;         // accepted clients; the producer sends the first lines at once

// ---------- the stream: web task (handler, close_fn), sender task, net_wifi task (stop) ----------
// Guarded by s_lock. Under the lock only non-blocking work: send with MSG_DONTWAIT, httpd_sess_trigger_close
// (queues work), httpd_req_async_handler_complete. No logging under the lock.
struct WatchClient {
    httpd_req_t* req = nullptr;   // async copy of the request (httpd_req_async_handler_begin)
    int fd = -1;
    bool headSent = false;
    watchstream::ChunkSender out;
};
static WatchClient s_cl;
static bool s_have = false;
static SemaphoreHandle_t s_lock = nullptr;
static StaticSemaphore_t s_lockMem;
static const TickType_t WATCH_LOCK_WAIT = pdMS_TO_TICKS(1000);
// Socket closed by the server while the lock could not be taken (watchOnSockClose, web task). The sender and
// the handler compare it with s_cl.fd under the lock and then forget the stream without touching the number,
// which may belong to a new connection by now. -1 = none.
static volatile int s_closedFd = -1;

static TaskHandle_t volatile s_task = nullptr;
static StackType_t s_stack[WATCH_TASK_STACK];   // this port counts the stack in bytes (wifi_mgr.cpp)
static StaticTask_t s_tcb;

static char s_data[watchstream::CHUNK_DATA_MAX];   // lines taken from the ring (sender task only)

// Response head: chunked, never ends while the client stays. Same headers as the other text responses.
static const char WATCH_HEAD[] =
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/plain; charset=utf-8\r\n"
    "Transfer-Encoding: chunked\r\n"
    "Cache-Control: no-store\r\n"
    "X-Content-Type-Options: nosniff\r\n"
    "\r\n";

// Ends the stream (lock held). closeSocket = ask the server to close the connection (not when the server has
// already closed it: the number may belong to a new connection by now).
static void retireLocked(bool closeSocket) {
    if (!s_have) return;
    s_active = false;
    if (s_cl.fd == s_closedFd) {            // already closed by the server: never close the number again
        closeSocket = false;
        s_closedFd = -1;
    }
    httpd_req_t* r = s_cl.req;
    if (closeSocket && r != nullptr) httpd_sess_trigger_close(r->handle, s_cl.fd);
    if (r != nullptr) httpd_req_async_handler_complete(r);
    s_cl.req = nullptr;
    s_cl.fd = -1;
    s_have = false;
}

// Why the stream ended, logged after the lock is released.
enum class WatchEnd : uint8_t { NONE, SEND_ERROR, STALLED };

// One sender pass (lock held): head first, then whole lines as chunks, until the socket stops accepting.
static WatchEnd serviceLocked(uint32_t now) {
    if (!s_have) return WatchEnd::NONE;
    for (int i = 0; i < 8; i++) {           // bounded: at most 8 pieces per pass
        if (s_cl.out.idle()) {
            if (!s_cl.headSent) {
                s_cl.out.loadRaw(WATCH_HEAD, sizeof(WATCH_HEAD) - 1, now);
                s_cl.headSent = true;
            } else {
                size_t n;
                portENTER_CRITICAL(&s_ringMux);
                n = s_ring.popLines(s_data, sizeof(s_data));
                portEXIT_CRITICAL(&s_ringMux);
                if (n == 0) break;
                s_cl.out.loadChunk(s_data, n, now);
            }
        }
        if (s_cl.fd == s_closedFd) {        // the server closed this socket without the lock
            retireLocked(false);
            return WatchEnd::SEND_ERROR;
        }
        size_t len = 0;
        const char* p = s_cl.out.pending(len);
        int r = send(s_cl.fd, p, len, MSG_DONTWAIT);
        if (r > 0) {
            s_cl.out.sent((size_t)r, now);
            diagTouchClient(now);           // an open stream counts as panel activity (stay-awake policy)
            continue;
        }
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) break;   // socket full
        retireLocked(true);                 // error or connection closed by the client
        return WatchEnd::SEND_ERROR;
    }
    if (s_cl.out.stalled(now, WATCH_STALL_MS)) {
        retireLocked(true);
        return WatchEnd::STALLED;
    }
    return WatchEnd::NONE;
}

static void watchTask(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(WATCH_POLL_MS));
        if (!s_active) continue;            // nothing to do (read without the lock; checked again under it)
        if (xSemaphoreTake(s_lock, WATCH_LOCK_WAIT) != pdTRUE) continue;
        WatchEnd e = serviceLocked(millis());
        xSemaphoreGive(s_lock);
        if (e == WatchEnd::SEND_ERROR) conLogf("[www] watch: client gone, stream closed");
        if (e == WatchEnd::STALLED) conLogf("[www] watch: client not reading, stream closed");
    }
}

bool watchBegin() {
    if (s_lock == nullptr) s_lock = xSemaphoreCreateMutexStatic(&s_lockMem);
    if (s_lock == nullptr) return false;
    if (s_task == nullptr) {
        s_task = xTaskCreateStaticPinnedToCore(watchTask, "net_watch", WATCH_TASK_STACK, nullptr, WATCH_TASK_PRIO,
                                               s_stack, &s_tcb, HTTP_TASK_CORE);
    }
    return s_task != nullptr;
}

esp_err_t watchHandle(httpd_req_t* req) {
    esp_err_t ret = ESP_OK;
    if (!httpRequireAuth(req, ret, HttpAccess::READ)) return ret;
    if (s_lock == nullptr || s_task == nullptr || httpStopRequested()) {
        return httpSendError(req, HttpStatus::UNAVAILABLE, "busy");
    }
    if (xSemaphoreTake(s_lock, WATCH_LOCK_WAIT) != pdTRUE) return httpSendError(req, HttpStatus::UNAVAILABLE, "busy");
    const bool replaced = s_have;
    retireLocked(true);                     // one client at a time: the old stream is closed
    httpd_req_t* copy = nullptr;
    if (httpd_req_async_handler_begin(req, &copy) != ESP_OK || copy == nullptr) {
        xSemaphoreGive(s_lock);
        return httpSendError(req, HttpStatus::UNAVAILABLE, "busy");
    }
    const int fd = httpd_req_to_sockfd(copy);
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));   // small lines go out at once (reverse)
    portENTER_CRITICAL(&s_ringMux);
    s_ring.clear();
    portEXIT_CRITICAL(&s_ringMux);
    s_closedFd = -1;                        // any earlier closure is handled; the number may be reused now
    s_cl.req = copy;
    s_cl.fd = fd;
    s_cl.headSent = false;
    s_cl.out.reset(millis());
    s_have = true;
    s_gen = s_gen + 1;
    s_active = true;
    xSemaphoreGive(s_lock);
    TaskHandle_t t = s_task;
    if (t != nullptr) xTaskNotifyGive(t);
    conLogf(replaced ? "[www] watch: new client, the old stream closed" : "[www] watch: client connected");
    return ESP_OK;                          // the sender task answers; the server does not touch the socket
}

void watchOnSockClose(httpd_handle_t hd, int fd) {
    (void)hd;
    // Wait for a sender pass in progress: after close() the number may be given to a new connection, and the
    // sender must never write to it. The lock is held only for non-blocking work, so the wait is short.
    const bool locked = s_lock != nullptr && xSemaphoreTake(s_lock, WATCH_LOCK_WAIT) == pdTRUE;
    if (locked) {
        if (s_have && s_cl.fd == fd) retireLocked(false);
        xSemaphoreGive(s_lock);
    } else {
        s_closedFd = fd;                    // no lock: the next sender pass or handler forgets the stream
    }
    close(fd);
}

void watchServerStop() {
    if (s_lock == nullptr || xSemaphoreTake(s_lock, WATCH_LOCK_WAIT) != pdTRUE) return;
    retireLocked(false);                    // httpd_stop closes the socket itself
    xSemaphoreGive(s_lock);
}

bool watchActive() { return s_active; }
uint32_t watchStackFree() {
    TaskHandle_t t = s_task;
    return t != nullptr ? (uint32_t)uxTaskGetStackHighWaterMark(t) : 0u;   // bytes on this port
}
uint32_t watchGen() { return s_gen; }

void watchPushLine(const char* line, size_t len) {
    if (!s_active) return;
    portENTER_CRITICAL(&s_ringMux);
    s_ring.push(line, len);
    portEXIT_CRITICAL(&s_ringMux);
    TaskHandle_t t = s_task;
    if (t != nullptr) xTaskNotifyGive(t);
}

#endif  // NET_ENABLED
