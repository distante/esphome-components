# What heap, socket and flash budget does the control page have?

Research for [#178](https://github.com/distante/esphome-components/issues/178), part of the map [#176](https://github.com/distante/esphome-components/issues/176). Facts and estimates only; the decisions belong to the map's tickets.

## Sources

| Source | Version | Cited as |
|---|---|---|
| Vendored ESPHome (submodule) | commit `1feda1b`, `__version__ = "2026.11.0"` (`esphome/const.py`) | paths under `esphome/esphome/components/` |
| ESP-IDF `esp_http_server` and lwIP Kconfig | `v5.5.6`, the version ESPHome recommends (`esp32/__init__.py:1249`) and the controller runs | [`httpd_main.c`](https://github.com/espressif/esp-idf/blob/v5.5.6/components/esp_http_server/src/httpd_main.c), [`httpd_parse.c`](https://github.com/espressif/esp-idf/blob/v5.5.6/components/esp_http_server/src/httpd_parse.c), [`httpd_txrx.c`](https://github.com/espressif/esp-idf/blob/v5.5.6/components/esp_http_server/src/httpd_txrx.c), [`esp_httpd_priv.h`](https://github.com/espressif/esp-idf/blob/v5.5.6/components/esp_http_server/src/esp_httpd_priv.h), [`esp_http_server.h`](https://github.com/espressif/esp-idf/blob/v5.5.6/components/esp_http_server/include/esp_http_server.h) |
| This repo | `main` at `47814e5` | `components/sec_touch_sniffer/…`, `.specs/sniffer.md` |
| Heap measurements on the real controller | [#30](https://github.com/distante/esphome-components/issues/30#issuecomment-6911212958), [#164](https://github.com/distante/esphome-components/issues/164) | issue comments |
| Two research builds (not flashed) | see [Research builds](#research-builds) | "budget build" |

**Estimate** marks every number not read from a source or a build.

## TL;DR

- **Heap is the limit, not sockets or flash.** With the sniffer and `bluetooth_proxy`, an API reconnect storm still crashes 2 of 6 runs; the same firmware without the sniffer (about 19 KB lighter) crashes 0 of 6. A control page next to the sniffer and BLE has no measured headroom.
- **Polling costs no persistent heap per phone.** One keep-alive socket per tab, a request scratch of at most 1 KB freed after each request, and requests run one at a time on the single httpd task.
- **An SSE stream holds heap per phone.** A session object, a deferred queue, and a send buffer of up to 5,254 B kept at its high-water mark. ESPHome's event source only works for `web_server` itself.
- **Stack:** the httpd task has 4,512 B. The sniffer's 288 B chunk writer serves a ~1.9 KB full-state JSON (estimate) with no heap and a small frame. A JSON document built on that stack does not fit.
- **Flash is plentiful.** The budget build uses 1,371,583 of 1,835,008 B (452 KB free). The sniffer page is 40,767 B gzipped; a control page is likely 10–20 KB (estimate).

## 1. Sockets and httpd clients

### How the limits are set

| Step | What it does | Evidence |
|---|---|---|
| `web_server_base.add_httpd_clients(n, who)` | calls `socket.consume_sockets(n, who)` and adds `n` to the httpd client count | `web_server_base/__init__.py:45-55` |
| `web_server_base:` itself | 1 listening TCP socket | `web_server_base/__init__.py:80-90` |
| `web_server_idf:` | 2 UDP control sockets of the httpd server | `web_server_idf/__init__.py:23`, `:30` |
| httpd client limit | `max_open_sockets = max(7, registered clients)`, capped by a user-set `CONFIG_LWIP_MAX_SOCKETS` minus 3 | `web_server_idf/__init__.py:21`, `:34-55`, `:60`; `web_server_idf.cpp:165` |
| lwIP socket pool | `CONFIG_LWIP_MAX_SOCKETS = max(10, TCP + UDP + TCP_LISTEN)` from all `consume_sockets` calls | `esp32/__init__.py:526`, `:2553-2612` |
| ESP-IDF check | `httpd_start()` refuses `max_open_sockets + 3 > CONFIG_LWIP_MAX_SOCKETS` | `httpd_main.c:502-507` |
| Full server | `lru_purge_enable = true`: a new client closes the least recently used session | `web_server_idf.cpp:167-171`; `httpd_main.c:54-61` |

### Clients each consumer registers

| Consumer | httpd clients | Reason given in the source |
|---|---|---|
| `web_server` | 5 | page resources, the SSE stream, POSTs that linger (`web_server/__init__.py:231-237`) |
| `sec_touch_sniffer` | 2 (`WEB_PAGE_CLIENTS`) | one polling tab, one spare (`components/sec_touch_sniffer/__init__.py:17-18`, `:46-49`) |
| `api` (not httpd) | 3 TCP + 1 listen | typical concurrent clients (`api/__init__.py:345-355`) |
| `captive_portal` (not httpd) | 3 TCP + 1 UDP | OS probes in AP mode (`web_server_base/__init__.py:63-71`) |

Budget build socket line (with the sniffer): `CONFIG_LWIP_MAX_SOCKETS 21 (TCP=13 [api=3, captive_portal=3, sec_touch_sniffer=2, web_server=5], UDP=5, TCP_LISTEN=3)`. httpd clients: 5 + 2 = 7, the floor. A control page registering 2 more makes 9 clients and 23 lwIP sockets.

**Cost of a registered but unused client:** one `struct sock_db` per `max_open_sockets`, allocated once at `httpd_start()` (`httpd_main.c:438`). It holds a 128 B `pending_data` buffer plus about a dozen pointers (`esp_httpd_priv.h:71-94`): **about 190 B each (estimate)**. The lwIP socket table entry is small. The real cost is an *open* connection (next section).

### Per connection: polling versus `/events`

| | Short polling of a JSON endpoint (keep-alive) | `web_server`'s `/events` SSE |
|---|---|---|
| Sockets per phone tab | 1, reused across polls | 1 held for the stream, plus 1 for page loads and POSTs |
| LRU purge | the idle poll socket can be purged; the next poll reconnects | the stream refreshes its LRU counter every 1 s (`LRU_REFRESH_INTERVAL_MS`), so other sockets are purged first (`web_server_idf.cpp:987-1014`, `web_server_idf.h:412`) |
| Persistent heap per phone | none in ESPHome or the handler; lwIP PCB and in-flight TCP buffers while the socket is open (estimate: a few hundred B, up to the 5,760 B send buffer while data is unacked, lwIP Kconfig `LWIP_TCP_SND_BUF_DEFAULT`) | `new AsyncEventSourceResponse` (`web_server_idf.cpp:749-757`), a `std::vector<DeferredEvent>` of 8 B per backed-up entity (`web_server_idf.h:286-301`, `:376`), and a tail buffer allocated on the first send stall, up to `TAIL_MAX_SIZE` = 5,120 + 128 + 6 = **5,254 B**, kept at its high-water mark (`web_server_idf.h:381`, `:400-408`; `web_server_idf.cpp:1090-1103`; `sse_chunk.h:22-23`). Same lwIP cost as polling. |
| Transient heap per request | ESP-IDF scratch for URI and headers, realloc'd up to 1,024 B (`CONFIG_HTTPD_MAX_REQ_HDR_LEN`, set by `web_server_idf/__init__.py:62`) and freed in `httpd_req_cleanup()` (`httpd_parse.c:506`, `:745`); a response header buffer freed after sending (`httpd_txrx.c:281`). Requests run one at a time, so this does not multiply with phones. | on connect, the config JSON and every entity's state, one entity per loop (`web_server_idf.cpp:866-899`, `:1137-1149`), built on the **main loop** with a 2,176 B JSON arena on its stack (`web_server_idf.cpp:1153-1161`, `json/json_util.h:189-190`) |
| What the stream carries | only what the page asks for | every entity in the config, and every log line up to 512 B while `log:` is on (default `true`, `web_server/__init__.py:281`, `web_server.h:43`) |
| Stalled phone | the request times out (`send_wait_timeout` 5 s, ESP-IDF default) | kept up to 20 s with no send progress before closing (`SEND_STALL_TIMEOUT_MS`, `web_server_idf.cpp:1052-1088`) |
| Can a component own one? | yes: an `AsyncWebHandler` on `web_server_base`, as the sniffer does | no: `AsyncEventSource` compiles only with `USE_WEBSERVER` and takes a `web_server::WebServer *` and its entity iterator (`web_server_idf.h:272`, `:421`). The page could subscribe to the stock `/events` instead, with the costs in this column. |

**Per-phone heap, estimate:** polling ≈ 0 B persistent above the open socket. SSE ≈ 100 B session object + up to 5.3 KB tail after any stall + the socket, per phone, for as long as the tab is open.

## 2. httpd task stack and a full-state JSON

### The stack

| Fact | Evidence |
|---|---|
| `config.stack_size = 4512` ("room for SerializationBuffer's 640-byte stack buffer and HTTP request handling") | `web_server_idf/web_server_idf.cpp:161-163` |
| `web_server_idf` fails its own build on any frame over 2,048 B, except the SSE JSON arena on the main loop | `web_server_idf.cpp:64-67` |
| Request bodies are read in 1,460 B chunks that "must live on the heap - the httpd task stack is too small" | `web_server_idf.cpp:70-71` |
| Each `canHandle()` builds a 513 B URL buffer on the stack (`URL_BUF_SIZE = CONFIG_HTTPD_MAX_URI_LEN + 1`, 512 + 1) | `web_server_idf.h:123`, `:421-428` |
| A 2,592 B frame on this stack crashed every sniffer probe request; the sniffer now warns on frames over 1,024 B and the compile test fails on it | commit `4ad3296`; `components/sec_touch_sniffer/sec_touch_sniffer.cpp:14-17` |
| There is no overflow check: a large frame silently corrupts memory | `sec_touch_sniffer.cpp:14-16` |

**Usable for a handler, estimate:** about 1–1.5 KB of frames. ESP-IDF's own frames and ESPHome's dispatch (the request object, a 513 B URL buffer) sit below the handler.

### What a full pair state needs

**Size, estimate:** a compact JSON object per pair is about 300 B. It holds level, label, mode, connected, the time program (enabled mask, 5 times, 5 levels, `SWITCH_TIME_COUNT`), running and next level, next change and `write_failed`. Six pairs (`FAN_LEVEL_IDS`, `components/sec_touch/protocol_ids.h:19`) plus clock, date and summer ventilation make **about 1.9 KB**, measured on a sample object.

| Way to build it | Stack | Heap per request | Evidence |
|---|---|---|---|
| Sniffer style: copy state under a lock into static scratch, write through `JsonChunkWriter`, `httpd_resp_send_chunk` | small frames | 0 | 256 B buffer (`JSON_CHUNK_BYTES`), 288 B object (`json_chunk_writer.h:15`, `:117`; [#164 sizes](https://github.com/distante/esphome-components/issues/164#issuecomment-7286250220)); chunked send (`sec_touch_sniffer.cpp:521-542`) |
| `web_server` style: `json::JsonBuilder` + `serialize()` + `request->send()` | 640 B `SerializationBuffer` | the ArduinoJson document on the heap, plus a heap copy of any output over 640 B, capped at 5,120 B (estimate for 1.9 KB: 3–5 KB transient) | `json/json_util.h:36`, `json_util.cpp:67`, `:147-148`; `web_server.cpp:95-99` |
| `JsonArena` on the httpd stack | 2,176 B arena + 640 B buffer | 0 | `json/json_util.h:189-190`: over the 2,048 B frame cap and the 2,592 B frame that crashed |
| `AsyncResponseStream` | small | the whole body (about 1.9 KB) | the sniffer spec rejects it because it buffers the body (`.specs/sniffer.md`, "Concurrency and RAM") |

**Static cost of the snapshot, estimate:** the binary copy of six pairs under the lock is a few hundred bytes. The sniffer's `RecordSnapshot` is 544 B.

## 3. Flash

### Partition room

| Fact | Value | Evidence |
|---|---|---|
| App partition on a 4 MB board (both OTA slots) | (4 MB − 512 KB overhead) / 2 = **1,835,008 B** | `esp32/__init__.py:3663-3688`, `:3755-3782` |
| Budget build, with the sniffer | 1,371,583 B used, **463,425 B free** | [Research builds](#research-builds) |
| Budget build, without the sniffer | 1,313,883 B used | same |
| The sniffer's flash cost | 57,700 B: page 40,767 B + about 17 KB of code | difference of the two builds |

### Pages

| Page | Gzipped size in flash | Evidence |
|---|---|---|
| Sniffer page | **40,767 B** (148,450 B bundled, ratio 0.275) | `gzipped_page()`, `page_bundle.py:193-195`, at `47814e5` |
| Stock UI v3, default (`local:` unset, Wi-Fi not AP-only) | 0: the page loads its JS and CSS from the internet | `web_server/__init__.py:363-373`, `:282` |
| Stock UI v3, `local: true` | 26,107 B gzip, or 23,232 B with `compression: br` | `INDEX_GZ` / `INDEX_BR` in `web_server/server_index_v3.h`, served from flash (`web_server.cpp:548-556`). The build log message says "roughly 78 KB" (`web_server/__init__.py:408`); the arrays are what is flashed. |
| Stock UI v2, `local: true` | 12,859 B gzip | `server_index_v2.h` |
| Control page | **10–20 KB, estimate**: a phone page with cards for up to six pairs, smaller than the sniffer page, at the sniffer's compression ratio | — |

A gzipped page served with `beginResponse(code, type, data, size)` is sent from flash with no RAM copy (`sec_touch_sniffer.cpp:513-519`, `web_server_idf.cpp:413`). Only one language is flashed (map decision).

**Worst case, estimate:** sniffer + control page + local v3 UI is about 40 + 20 + 26 = 86 KB of pages, under a fifth of the 452 KB free.

## 4. Heap headroom: what the sniffer work shows

### Measurements on the controller

| Setup | Storm runs crashed | Min free since boot | Evidence |
|---|---|---|---|
| Idle, old sniffer, BLE proxy, `web_server` v3, no storm | — | ~57 KB pessimistic, largest block ~31 KB | [#30](https://github.com/distante/esphome-components/issues/30#issuecomment-6911212958) |
| Old sniffer (25.3 KB heap + 6.5 KB static), BLE | 5/5 | 23.8–25.0 KB | [#164](https://github.com/distante/esphome-components/issues/164#issuecomment-7288036155) |
| Packed pool sniffer (~12 KB heap + 6.5 KB static), BLE | **2/6** | 24.0–24.7 KB | same |
| No sniffer, BLE | 0/6 (0/9 with earlier runs) | 28.9 KB | same |
| Packed pool sniffer, BLE off | 0/6 | 158.5 KB | same |
| No sniffer + dummy blocks of the old sniffer's size | 4/6 | 24.0–25.3 KB | [#164](https://github.com/distante/esphome-components/issues/164) (H1) |

The storm: Home Assistant connected, 2 extra API clients that connect, list entities and disconnect in a loop, and `esphome logs`. Crashes are a failed `operator new` in the API's `DeferredBatch` while listing entities.

### What it means for the control page

- **Any memory counts.** Static DRAM and heap both come out of the same internal RAM. The dummy-block build showed "any 32 KB has the same effect" ([#164](https://github.com/distante/esphome-components/issues/164), H1).
- **BLE takes the room.** BLE drops available DRAM from 180,736 to 124,580 B on the device ([#164](https://github.com/distante/esphome-components/issues/164#issuecomment-7288036155)); the budget build reports the same 124,580 B.
- **Sniffer + BLE + control page: no headroom.** That firmware is already at 2/6. #164's conclusion: it "needs about 6 KB more free RAM while the Bluetooth proxy runs".
- **Control page + BLE, no sniffer: some headroom.** That firmware has about 19 KB more than the 2/6 build. The crash rate is not a clean function of min free (5/5 and 2/6 overlap at 24–25 KB), so there is no measured safe threshold.
- **Min free is a poor alarm.** Heap sampled every 2 s never went below about 26 KB while the device aborted, and `Heap Largest Block` read 23,552 B in every sample ([#164](https://github.com/distante/esphome-components/issues/164)). Only the storm loop shows the effect.

### A budget that follows from it (estimate)

| Item | Polling page, sniffer style | SSE per phone (stock `/events`) |
|---|---|---|
| Static DRAM | state snapshot + chunk writer ≈ 0.5–1 KB | — |
| Persistent heap | 0 | ≈ 0.1 KB + up to 5.3 KB tail, per phone |
| Two more httpd clients | ≈ 0.4 KB of `sock_db` | same |
| Transient heap per request | ≤ 1 KB scratch + header buffer, one request at a time | main-loop JSON per event, every session |

Next to the sniffer and BLE, even the polling page's ~1–1.5 KB raises the storm crash risk above 2/6. Without the sniffer, it uses a small part of the ~19 KB gap.

### Research builds

Two `esphome compile` runs with the controller's component mix: esp32dev, ESP-IDF 5.5.6, `api` (encrypted), `ota`, Wi-Fi with AP fallback, `captive_portal`, `web_server` v3, `esp32_ble_tracker` + `bluetooth_proxy` (active), `sec_touch` with 5 fans; one with `sec_touch_sniffer:`, one without. No time-program entities, no sensors, default logger, so the device's firmware is larger than these.

| Build | Flash used | Static DRAM | DRAM total | lwIP sockets |
|---|---|---|---|---|
| With sniffer | 1,371,583 B | 76,796 B | 124,580 B | 21 |
| Without sniffer | 1,313,883 B | 70,260 B | 124,580 B | 19 |
| Difference | 57,700 B | 6,536 B (#164 measured 6,528 B) | — | 2 |

## Open

- **Real per-connection lwIP cost** (PCB, pbufs) on the controller: not in the source as a number; read heap with a phone polling versus streaming.
- **The storm loop with the control page**, with and without the sniffer, BLE on: the only test that shows whether a budget holds ("Device check" in the map).
- **ESP-IDF's own frame depth** under a handler on the 4,512 B stack: not measured; a stack high-water reading (`uxTaskGetStackHighWaterMark` on the httpd task) would settle it.
- **Control page size**: an estimate until the page exists.
