// Mock SEC-Touch device: serves the bundled page at /, web_server-style /events, and the REST writes the page sends.
// Usage: node server.mjs <dir with page.html, protocol.json, manifest.json> <port>
import http from "node:http";
import fs from "node:fs";
import path from "node:path";

const dir = process.argv[2];
const port = Number(process.argv[3] ?? 8765);
const P = JSON.parse(fs.readFileSync(path.join(dir, "protocol.json"), "utf8"));
const M = JSON.parse(fs.readFileSync(path.join(dir, "manifest.json"), "utf8"));
const levelOptions = Object.values(P.levelNames).filter((n) => n !== P.levelNames["255"]);

const states = new Map();
const put = (msg) => states.set(msg.id, { ...states.get(msg.id), ...msg });
const text = (id, value) => put({ id, value, state: value });
const sw = (id, on) => put({ id, value: on, state: on ? "ON" : "OFF" });

function reset() {
  states.clear();
  for (const pair of M.pairs) {
    put({ id: pair.fan, value: true, state: "ON", speed_level: 2 });
    text(pair.mode_text, P.normalMode);
    if (pair.running_level) text(pair.running_level, "level 2");
    put({ id: pair.write_failed, event_type: "", event_types: P.failures });
    if (pair.switch_time_in_effect) text(pair.switch_time_in_effect, `${P.switchTimePrefix}1`);
    const times = ["06:30:00", "12:00:00", "22:00:00"];
    (pair.switch_times ?? []).forEach((e, i) => {
      sw(e.enabled, true);
      put({ id: e.time, value: times[i], state: times[i] });
      put({ id: e.level, value: "level 3", state: "level 3", option: levelOptions });
    });
  }
  sw(M.panel.summer_ventilation, false);
  put({ id: M.panel.link_problem, value: false, state: "OFF" });
  put({ id: M.panel.clock_drift, value: 42, state: "42 s" });
}
reset();

const clients = new Set();
const posts = [];
const send = (res, msg) => res.write(`event: state\ndata: ${JSON.stringify(msg)}\n\n`);
function publish(id) {
  const msg = states.get(id);
  for (const c of clients) send(c, msg);
}
function setAndPublish(msg) {
  put(msg);
  publish(msg.id);
}

const pairByFan = (id) => M.pairs.find((p) => p.fan === id);

function write(url) {
  const parts = url.pathname.split("/").slice(1).map(decodeURIComponent);
  const q = url.searchParams;
  if (url.pathname === P.modePath) {
    const pair = M.pairs.find((p) => String(p.fan_number) === q.get(P.modeFanNumberKey));
    setTimeout(() => setAndPublish({ id: pair.mode_text, value: q.get(P.modeKey), state: q.get(P.modeKey) }), 150);
    return true;
  }
  const action = parts.pop();
  const id = parts.join("/");
  const domain = parts[0];
  if (!states.has(id)) return false;
  setTimeout(() => {
    if (domain === "fan") {
      const pair = pairByFan(id);
      if (action === "turn_off") {
        setAndPublish({ id, value: false, state: "OFF" });
        setAndPublish({ id: pair.mode_text, value: P.modeTextOff, state: P.modeTextOff });
      } else {
        setAndPublish({ id, value: true, state: "ON", speed_level: Number(q.get("speed_level")) });
        setAndPublish({ id: pair.mode_text, value: P.normalMode, state: P.normalMode });
      }
    } else if (domain === "switch") {
      setAndPublish({ id, value: action === "turn_on", state: action === "turn_on" ? "ON" : "OFF" });
    } else if (domain === "time") {
      const v = `${q.get("value")}:00`;
      setAndPublish({ id, value: v, state: v });
    } else if (domain === "select") {
      setAndPublish({ id, value: q.get("option"), state: q.get("option") });
    } else if (domain === "button") {
      setAndPublish({ id: M.panel.clock_drift, value: 0, state: "0 s" });
    }
  }, 150);
  return true;
}

const server = http.createServer((req, res) => {
  const url = new URL(req.url, `http://localhost:${port}`);
  if (req.method === "GET" && url.pathname === "/") {
    res.writeHead(200, { "Content-Type": "text/html; charset=utf-8" });
    res.end(fs.readFileSync(path.join(dir, "page.html")));
  } else if (req.method === "GET" && url.pathname === "/events") {
    res.writeHead(200, { "Content-Type": "text/event-stream", "Cache-Control": "no-cache" });
    for (const msg of states.values()) send(res, msg);
    clients.add(res);
    req.on("close", () => clients.delete(res));
  } else if (url.pathname === "/__posts") {
    res.writeHead(200, { "Content-Type": "application/json" });
    res.end(JSON.stringify(posts));
  } else if (url.pathname === "/__reset") {
    posts.length = 0;
    reset();
    res.end("ok");
  } else if (url.pathname === "/__set") {
    // Another client's change: ?id=&value= (JSON value).
    const id = url.searchParams.get("id");
    const value = JSON.parse(url.searchParams.get("value"));
    setAndPublish({ id, value, state: String(value) });
    res.end("ok");
  } else if (req.method === "POST") {
    posts.push(decodeURIComponent(url.pathname) + url.search);
    res.writeHead(write(url) ? 200 : 404);
    res.end();
  } else {
    res.writeHead(404);
    res.end();
  }
});
server.listen(port, () => console.log(`mock on ${port}`));
