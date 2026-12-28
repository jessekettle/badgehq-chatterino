// Copies the usercard art out of the BadgeHQ repo into resources/badgehq/card.
// Run again when a backdrop, pattern or border is added:
//   node tools/badgehq-card-art.mjs ../badgehq
import { copyFileSync, mkdirSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { pathToFileURL } from "node:url";

const site = resolve(process.argv[2] ?? "../badgehq");
const out = resolve(import.meta.dirname, "../resources/badgehq/card");
const need = createRequire(join(site, "package.json"));
const { buildSync } = need("esbuild");
const sharp = need("sharp");

const built = join(tmpdir(), "badgehq-card-art.mjs");
buildSync({
  stdin: {
    contents: 'export * from "./src/lib/cardStyle";',
    resolveDir: site,
    loader: "ts",
  },
  bundle: true,
  format: "esm",
  platform: "node",
  outfile: built,
});
const art = await import(pathToFileURL(built).href);

rmSync(out, { recursive: true, force: true });
mkdirSync(join(out, "scenes"), { recursive: true });

const files = readdirSync(join(site, "public/backdrops")).filter((f) => f.endsWith("-tall.svg"));
for (const f of files) copyFileSync(join(site, "public/backdrops", f), join(out, "scenes", f.replace("-tall", "")));

// these are drawn to the card's shape
const drawn = art.CARD_SCENES.map((s) => s.id).filter((id) => id !== "none" && !art.isFileScene(id));
for (const id of drawn)
  for (let a = 10; a <= 20; a += 2) writeFileSync(join(out, "scenes", `${id}_${a}.svg`), art.sceneSvg(id, "tall", a / 10));

const patterns = {};
for (const { id } of art.CARD_PATTERNS) {
  const tile = art.patternTile(id, "#ffffff");
  if (tile) patterns[id] = tile;
}
writeFileSync(
  join(out, "card.json"),
  JSON.stringify({ patterns, borders: art.BORDER_FX, glints: art.GLINT_COLOURS, strength: art.STRENGTH_OPACITY }, null, 1) + "\n",
);

// the wavy glint is drawn into the site's stylesheet, so read it from there
let css = "";
art.ensureCardStyleCss({
  addEventListener() {},
  getElementById: () => null,
  createElement: () => ({ set textContent(v) { css = v; } }),
  head: { appendChild() {} },
});
for (const [file, part] of [["waves-a", "before"], ["waves-b", "after"], ["rain-a", "before", "pixels"], ["rain-b", "after", "pixels"]].map(
  ([f, p, k = "enchanted"]) => [f, `.bhqcs-glint-${k}::${p}{background`],
)) {
  const from = css.indexOf(part);
  const url = /url\("data:image\/svg\+xml,([^"]+)"\)/.exec(css.slice(from))[1];
  await sharp(Buffer.from(decodeURIComponent(url))).png({ compressionLevel: 9 }).toFile(join(out, `${file}.png`));
}

console.log(`${files.length} backdrops, ${drawn.length} drawn ones, ${Object.keys(patterns).length} patterns`);
