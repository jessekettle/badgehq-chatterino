// The logos on the vanity window's Order tab, from the BadgeHQ site.
//   node tools/badgehq-source-logos.mjs <badgehq folder>
import { createRequire } from "node:module";
import { mkdirSync, readFileSync, statSync } from "node:fs";
import { join, resolve } from "node:path";

const SIZE = 96;
const site = resolve(process.argv[2] ?? "../badgehq");
const sharp = createRequire(join(site, "package.json"))("sharp");
const out = resolve(import.meta.dirname, "../resources/badgehq/sources");
mkdirSync(out, { recursive: true });

const list = readFileSync(join(site, "src/lib/badgeSources.ts"), "utf8");
const icons = [...list.matchAll(/\{ id: "([^"]+)",.*?icon: "([^"]+)"/g)].map((m) => [m[1], m[2]]);
icons.push(["twitch", "twitch.svg"], ["7tv", "7tv.svg"], ["badgehq", "badgehq.png"], ["homies-sup", "homies-supporter.png"]);

for (const [id, icon] of icons) {
  const file = join(out, `${id}.png`);
  await sharp(join(site, "public/sources", icon), icon.endsWith(".svg") ? { density: 400 } : {})
    .resize(SIZE, SIZE, { fit: "contain", background: "#0000" })
    .png({ palette: true })
    .toFile(file);
  console.log(id, statSync(file).size);
}
