# Owning `/` while the stock web UI stays reachable

Research for [#177](https://github.com/distante/esphome-components/issues/177) (part of [#176](https://github.com/distante/esphome-components/issues/176)). Facts and options only; no design decision.

**Sources.**

- The vendored submodule `esphome/` at `1feda1bc` (`__version__ = "2026.11.0"`, `esphome/esphome/const.py:7`). Paths below are relative to `esphome/esphome/components/` unless stated otherwise.
- The stock UI's own source: [esphome/esphome-webserver](https://github.com/esphome/esphome-webserver) at `619c8e91` (`main`, 2026-08-24), `packages/v2/src` and `packages/v3/src`.
- The Arduino server library: [ESP32Async/ESPAsyncWebServer](https://github.com/ESP32Async/ESPAsyncWebServer) `v3.12.1`, the version ESPHome pins (`web_server_base/__init__.py:135`).
- [esphome.io/components/web_server](https://esphome.io/components/web_server/), for the user-facing options.

**"ESP-IDF" and "Arduino" here.** Every ESP32 build uses ESPHome's `web_server_idf` shim over ESP-IDF `esp_http_server`, whichever framework it uses (`web_server_base/__init__.py:18-23`, `web_server_base.h:9-14`). "Arduino" below means ESP8266, RP2040 and LibreTiny with ESPAsyncWebServer. sec_touch and the sniffer run on ESP32, so the ESP-IDF column is the one that applies.

## TL;DR

- **First match wins, on both servers.** Handlers are tried in the order they were added. We can go first by calling `add_handler()` before `web_server` does.
- **`/` is hard-coded.** `web_server` has no base-path option. `js_url`, `css_url`, `js_include` and `css_include` only change the assets the page loads.
- **The stock UI can't simply move to a sub-path.** Its JavaScript builds every URL (`/events`, REST, `/update`) from `location.pathname`. Served at `/esphome`, it would call `/esphome/events`, `/esphome/sensor/...`, and `web_server` only answers at the root.
- **What works without a rewrite: a query marker on `/`.** Our `canHandle()` claims `GET /` unless the query has a marker, such as `/?ui=esphome`. Then the request falls through to `web_server`, and the stock UI's base path is `""`, so all its calls stay at the root.
- **Our page can use the stock REST API and `/events`.** Same origin, same paths. One gap: the fan REST API has no `preset_mode`, so mode changes need `mode_select` (`components/sec_touch/examples/webserver-fallback.yaml:3-5`) or our own endpoint.
- **Without `web_server`**, our component must call `init()` and count its own httpd clients. It gets no auth, no `/events`, no REST API and no log stream. Cross-origin requests are refused, and web OTA only works because our `init()` starts the server.

## 1. How handlers are matched

| Step | ESP-IDF (`web_server_idf`) | Arduino (ESPAsyncWebServer 3.12.1) |
|---|---|---|
| Server routes | One catch-all URI handler each for GET, POST and OPTIONS, with a `uri_match_fn` that always matches (`web_server_idf.cpp:166-197`) | All requests |
| Adding | `addHandler()` appends to a vector (`web_server_idf.h:234-237`) | `addHandler()` appends to a list (`src/WebServer.cpp:97-100`) |
| Matching | First handler whose `canHandle()` is true; otherwise `onNotFound`, otherwise 404 (`web_server_idf.cpp:262-276`) | First handler whose `filter()` and `canHandle()` are true; otherwise the catch-all (`src/WebServer.cpp:142-151`) |
| POST with a raw body or multipart (OTA) | Same first-match loop (`web_server_idf.cpp:278-292`, `:1355-1361`) | Same loop, run once the headers are in (`src/WebRequest.cpp:1010-1014`) |
| Query string | Cut off before matching by `url_to()` (`web_server_idf.cpp:344-354`) | Cut off into GET params (`src/WebRequest.cpp:329-336`) |
| Rewrites | None in the shim | `_rewriteRequest()` runs before matching (`src/WebServer.cpp:131-140`), but ESPHome registers none |

`WebServerBase` keeps its own list and hands it to the server in the same order (`web_server_base.cpp:130-139`, `web_server_base.h:114-115`). `add_handler()` before `init()` only queues, so the order is the order of `add_handler()` calls.

### Who adds handlers, and when

| Handler | Added in | Setup priority | URLs it claims |
|---|---|---|---|
| `captive_portal` | `start()`, when the fallback AP comes up (`captive_portal.cpp:83-89`) | `WIFI + 1` (`:130-133`) | every GET while active (`captive_portal.h:28-33`) |
| `web_server` events (ESP-IDF only) | `setup()` (`web_server.cpp:458-460`) | `WIFI - 1` (`:546`) | `GET /events` (`web_server_idf.h:425-430`) |
| `web_server` | `setup()` (`web_server.cpp:461`) | `WIFI - 1` | `/` with **any** method, `/0.css`, `/0.js`, `/events` on Arduino, `/<domain>/...` (`web_server.cpp:2269-2412`) |
| `ota: web_server` | `setup()` (`web_server/ota/ota_web_server.cpp:233-243`) | `AFTER_WIFI` (`ota_web_server.h:16`) | `POST /update` (`ota_web_server.cpp:15-38`) |
| sniffer (prior art) | `setup()` (`components/sec_touch_sniffer/sec_touch_sniffer.cpp:47-48`) | `WIFI - 1` (`sec_touch_sniffer.h:71`) | its own routes |

Components with the same setup priority run in registration order, because the sort is stable (`core/application.cpp:45-63`, `:77`). `web_server` registers from `to_code` at `CoroPriority.WEB` = 40 (`web_server/__init__.py:513`, `coroutine.py:138`). A component with the default `to_code` priority (0, `coroutine.py:150`) registers later, so at `WIFI - 1` it is added **after** `web_server`.

Ways to go first:

| Option | How | Note |
|---|---|---|
| Higher setup priority | `get_setup_priority()` between `WIFI - 1` and `WIFI` (e.g. `WIFI - 0.5f`), and `add_handler()` + `init()` in `setup()` | Explicit; still runs after WiFi's own setup (`core/component.h:50`) |
| Earlier `to_code` | `@coroutine_with_priority` above 40, same setup priority | Relies on the tie-break; easy to break by accident |

## 2. Is `/` hard-coded?

Yes.

- `canHandle()` and `handleRequest()` compare the path to `"/"` (`web_server.cpp:2279`, `:2423-2426`). The match ignores the method.
- The schema has no base-path or prefix option (`web_server/__init__.py:250-284`); the online docs list none either.
- The options that look related only change assets:

| Option | Effect |
|---|---|
| `js_url`, `css_url` | URLs written into the generated index page (`web_server/__init__.py:478-493`); defaults are `oi.esphome.io` (`:100-107`) |
| `js_include`, `css_include` | Files served at fixed `/0.js` and `/0.css` (`web_server.cpp:2286-2293`, `:593-609`) |
| `local` | Embeds the whole UI as the `/` response (`web_server.cpp:548-557`) |

`WebServer::handle_index_request()` is public (`web_server.h:271-272`) and `global_web_server` is exported (`web_server.h:711`), so another handler can serve the stock page at any path. The page then misbehaves there; see 3.

## 3. What the stock UI needs at a sub-path

The UI computes its base from the page path, with a trailing `/` removed:

```ts
// packages/v3/src/esp-entity-table.ts:72-75 (v2: packages/v2/src/esp-entity-table.ts:49-52)
export function getBasePath() {
  let str = window.location.pathname;
  return str.endsWith("/") ? str.slice(0, -1) : str;
}
```

| Stock UI call | URL it builds | Source | Served by `web_server` at |
|---|---|---|---|
| Live state, ping, logs | `<base>/events` | v3 `esp-app.ts:16`, v2 `esp-app.ts:12` | `/events` only |
| Entity state, actions | `<base>/<domain>/<name>[/<action>]` | v3 `esp-entity-table.ts:93-120`, `:309` | root only (`web_server.cpp:107-191`) |
| OTA upload | `<base>/update` | v3 `esp-app.ts:204-208` | `POST /update` only |
| Logs | arrive as `log` events on `/events` (`web_server.cpp:531-536`) | | |
| `auth` | browser re-sends credentials to the same origin; `GuardMiddlewareHandler` wraps every `add_handler()` handler (`web_server_base.cpp:103-132`) | | any path |
| Script | `js_url` is absolute by default; `js_include` is `/0.js` (`web_server/__init__.py:478-493`) | | any path |

So with base `/esphome` every call misses. The options:

| Option | ESP-IDF | Arduino | Cost |
|---|---|---|---|
| **A. Query marker on `/`** (`/?ui=esphome`) | Our `canHandle()` returns false when the marker is there; `hasArg()` reads the query (`web_server_idf.cpp:693-695`). `web_server` serves `/`, and `pathname` is `/`, so base is `""` | Same: `url()` has no query (`src/WebRequest.cpp:329-336`) | None; not a real sub-path |
| **B. Real sub-path with prefix strip** | Rewrite `httpd_req_t::uri` in place (the request converts to `httpd_req_t *`, `web_server_idf.h:194`), then call `web_server` ourselves. `/events` goes to `events_`, which is `protected` (`web_server.h:535`, `:614`); OTA multipart needs `handleUpload` forwarding | `server.rewrite()` exists (`src/WebServer.cpp:69-93`), but the server object belongs to `WebServerBase` | Depends on internals; breaks `/events` on ESP-IDF |
| **C. Sub-path page that resets the URL** | Serve the stock index at `/esphome` with a script that runs `history.replaceState(…, "/")` before the UI loads | Same | Address bar shows `/`; reload lands on our page |

## 4. Our page on the stock API

Owning `GET /` leaves every other `web_server` route where it was, so our page calls them same-origin. The origin guard allows same-origin requests (`web_server_base/origin.cpp:14-24`).

Shared rules:

- Entity URL: `/<domain>/<entity name>`, plus `/<action>` for POST. It matches the **name**, URL-decoded, not the object ID (`web_server.cpp:193-220`, `:101-106`).
- Internal entities give 404 unless `include_internal` is set (`web_server.cpp:196-198`).
- `?detail=all` adds the config fields (`web_server.cpp:688-691`).
- Actions run on the main loop through `defer()`; the reply is 200 before the action runs (`web_server.h:53`).
- On ESP-IDF a POST without `Content-Length` gets 411 (`web_server_idf.cpp:203-207`).

| Domain | GET JSON fields | POST actions and params | Source |
|---|---|---|---|
| `fan` | `id`, `state` `ON`/`OFF`, `value`, `speed_level`, `speed_count`, `oscillation` if supported | `toggle`; `turn_on`/`turn_off` with `speed_level`, `oscillation`. **No `preset_mode`** | `web_server.cpp:928-1000` |
| `select` | `id`, `state`, `value`; `option` list with `detail=all` | `set?option=` | `:1442-1495` |
| `datetime` | `id`, `state` = `value` = `YYYY-MM-DD HH:MM:SS` | `set?value=`; empty gives 409 | `:1328-1379` |
| `switch` | `id`, `state` `ON`/`OFF`, `value`; `assumed_state` with `detail=all` | `toggle`, `turn_on`, `turn_off` | `:801-850` |
| `button` | `id` only | `press` | `:853-886` |
| `sensor` | `id`, `state` (formatted with unit, `NA` for NaN), `value`; `uom` with `detail=all` | none (GET only, `:2312-2330`) | `:701-736` |
| `text_sensor` | `id`, `state`, `value` | none (GET only) | `:744-777` |
| `event` | `id`, `event_type` once fired; `event_types`, `device_class` with `detail=all` | none (GET only) | `:2163-2209` |

`date` and `time` domains exist separately (`web_server.cpp:1217`, `:1272`).

`/events` stream (ESP-IDF: `web_server_idf.cpp:866-898`; Arduino: `web_server.cpp:378-400`):

| Event | When | Data |
|---|---|---|
| `ping` | on connect, then every 10 s | on connect: `title`, `comment`, `ota`, `log`, `lang`, `uptime` (`web_server.cpp:426-444`); later only `uptime` (`:473-479`) |
| `sorting_group` | on connect, v3 sorting only | `name`, `sorting_weight` |
| `state` | on connect: every entity with `detail=all`; then each state change | the GET JSON above (`list_entities.cpp:17-19`, `web_server.cpp:693-696`) |
| `log` | each log line, if `log: true` | the line (`web_server.cpp:531-536`) |

Buttons send no state change, only their entry on connect.

## 5. With `web_server_base` only

| Concern | What happens without `web_server:` | Source |
|---|---|---|
| Server start | Nobody calls `init()` unless we do; the sniffer does | `web_server_base.h:98-116`; `sec_touch_sniffer.cpp:47` |
| Loading `web_server_base` | Not auto-loaded by a plain component; needs `web_server_base:` in YAML or our `AUTO_LOAD` | `web_server_base/__init__.py:93-100`; `components/sec_touch_sniffer/__init__.py:67-70` |
| httpd clients | `web_server` registers 5; without it we must call `add_httpd_clients()`. ESP-IDF still allows at least 7 | `web_server/__init__.py:231-237`; `web_server_idf/__init__.py:19-21`, `:34-39` |
| Auth | None: only `web_server` sets credentials, `check_auth_` compiles to `true` | `web_server/__init__.py:569-588`; `web_server_base.cpp:46-76` |
| Cross-origin requests | Refused: no `allowed_origins`, so only same-origin or no-`Origin` requests pass. Responses still carry `Access-Control-Allow-Origin: *` | `web_server_base.cpp:78-87`; `origin.cpp:9-34`; `web_server_base.h:111` |
| REST, `/events`, log stream | Gone: all live in `web_server` | `web_server.cpp:446-480` |
| Web OTA | `ota: web_server` needs only `web_server_base`, but adds its handler without `init()`; it works once our component calls `init()` | `web_server/ota/__init__.py:24`; `ota_web_server.cpp:233-243` |
| Captive portal | Unchanged; it calls `init()` and adds its handler on `start()` | `captive_portal.cpp:83-89` |
| SSE of our own | `AsyncEventSource` is tied to `web_server::WebServer`, so our own live updates need polling or a hand-written stream | `web_server_idf.h:417-421` |

## Not settled

- **Option B on a real device:** whether rewriting `httpd_req_t::uri` is safe while ESP-IDF still uses the request was not tested. `events_` being `protected` blocks it either way.
- **Captive portal on `/`:** our `GET /` handler is added before `captive_portal`'s, so in fallback-AP mode the portal page would no longer answer at `/`. `web_server` already does the same today; not checked on a device.
