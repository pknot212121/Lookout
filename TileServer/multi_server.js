"use strict";

const http = require("node:http");
const Database = require("better-sqlite3");

const args = process.argv.slice(2);

if (args.length !== 0 && args.length !== 6) {
  console.error("Użycie: node server.js [face0 face1 face2 face3 face4 face5]");
  process.exit(1);
}

// bez argumentów: face0.mbtiles ... face5.mbtiles z bieżącego katalogu
const PATHS = args.length === 6 ? args : Array.from({ length: 6 }, (_, i) => `face${i}.mbtiles`);
const PORT = Number(process.env.PORT) || 8070;
const HOST = process.env.HOST || "0.0.0.0";

function openFace(path, face) {
  const db = new Database(path, { readonly: true, fileMustExist: true });
  db.pragma("query_only = ON");
  db.pragma("cache_size = -65536"); // 64 MB na bazę
  db.pragma("mmap_size = 1073741824");

  const stmt = db.prepare(
    "SELECT tile_data FROM tiles WHERE zoom_level = ? AND tile_column = ? AND tile_row = ?"
  );
  const metadata = Object.fromEntries(
    db.prepare("SELECT name, value FROM metadata").all().map((r) => [r.name, r.value])
  );
  const minZoom = Number(metadata.minzoom ?? 0);
  const maxZoom = Number(metadata.maxzoom ?? 30);

  console.log(`Ściana ${face}: ${path} (format=${metadata.format}, zoom ${minZoom}-${maxZoom})`);
  return { db, stmt, metadata, minZoom, maxZoom };
}

const faces = PATHS.map(openFace);

function detectMime(buf) {
  if (buf.length >= 8 && buf[0] === 0x89 && buf[1] === 0x50) return "image/png";
  if (buf.length >= 3 && buf[0] === 0xff && buf[1] === 0xd8) return "image/jpeg";
  if (buf.length >= 12 && buf.toString("ascii", 0, 4) === "RIFF" && buf.toString("ascii", 8, 12) === "WEBP")
    return "image/webp";
  return "application/octet-stream";
}

const TILE_RE = /^\/tile\/([0-5])\/(\d{1,2})\/(\d{1,9})\/(\d{1,9})(?:\.\w+)?$/;

function send(res, status, headers, body) {
  res.writeHead(status, {
    "Access-Control-Allow-Origin": "*",
    "Access-Control-Allow-Methods": "GET, HEAD, OPTIONS",
    "Access-Control-Allow-Headers": "Range, Content-Type",
    ...headers,
  });
  res.end(body);
}

const server = http.createServer((req, res) => {
  if (req.method === "OPTIONS") return send(res, 204, {});
  if (req.method !== "GET" && req.method !== "HEAD") {
    return send(res, 405, { Allow: "GET, HEAD, OPTIONS" });
  }

  const { pathname } = new URL(req.url, "http://localhost");

  if (pathname === "/metadata") {
    return send(
      res,
      200,
      { "Content-Type": "application/json", "Cache-Control": "public, max-age=3600" },
      JSON.stringify(faces[0].metadata)
    );
  }

  const m = TILE_RE.exec(pathname);
  if (!m) return send(res, 404, { "Content-Type": "text/plain" }, "Not found");

  const [face, z, x, y] = m.slice(1).map(Number);
  const { stmt, minZoom, maxZoom } = faces[face];
  const n = 2 ** z;

  if (z < minZoom || z > maxZoom || x >= n || y >= n) {
    return send(res, 404, { "Content-Type": "text/plain" }, "Tile out of range");
  }

  let row;
  try {
    row = stmt.get(z, x, n - 1 - y); // XYZ -> TMS
  } catch (err) {
    console.error(`Błąd SQLite (ściana ${face}):`, err);
    return send(res, 500, { "Content-Type": "text/plain" }, "Internal error");
  }

  if (!row) {
    return send(res, 404, { "Content-Type": "text/plain", "Cache-Control": "public, max-age=300" }, "No tile");
  }

  const data = row.tile_data;
  send(
    res,
    200,
    {
      "Content-Type": detectMime(data),
      "Content-Length": data.length,
      "Cache-Control": "public, max-age=3600",
    },
    req.method === "HEAD" ? undefined : data
  );
});

server.listen(PORT, HOST, () => {
  console.log(`Serwer: http://${HOST}:${PORT}/tile/{face}/{z}/{x}/{y}`);
});

function shutdown() {
  server.close(() => {
    for (const { db } of faces) db.close();
    process.exit(0);
  });
}
process.on("SIGINT", shutdown);
process.on("SIGTERM", shutdown);