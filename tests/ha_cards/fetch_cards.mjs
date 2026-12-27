// Downloads the pinned card bundles of cards.json into .cards/ and checks each one's sha256.
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const HERE = dirname(fileURLToPath(import.meta.url));
const CARDS_DIR = join(HERE, ".cards");
const sha256 = (bytes) => createHash("sha256").update(bytes).digest("hex");

mkdirSync(CARDS_DIR, { recursive: true });
for (const card of JSON.parse(readFileSync(join(HERE, "cards.json"), "utf8"))) {
  const path = join(CARDS_DIR, card.file);
  if (existsSync(path) && sha256(readFileSync(path)) === card.sha256) {
    continue;
  }
  const response = await fetch(card.url);
  if (!response.ok) {
    throw new Error(`${card.url}: HTTP ${response.status}`);
  }
  const bytes = Buffer.from(await response.arrayBuffer());
  if (sha256(bytes) !== card.sha256) {
    throw new Error(`${card.url}: sha256 ${sha256(bytes)}, expected ${card.sha256}`);
  }
  writeFileSync(path, bytes);
  console.log(`fetched ${card.file}`);
}
