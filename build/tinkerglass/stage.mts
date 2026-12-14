// SPDX-License-Identifier: AGPL-3.0-or-later
// Turns a tinkerglass bundle into the version folder that `tgd commit` would write, so our installer can
// push it to /data/local/tmp/odji/tg/vendor/<dir> with adb. Nothing goes to /vendor and tgd never commits.
// It uses tinkerglass' own makePlan, so the index is the same one their installer makes.
// Usage (from the tinkerglass tree): tsx stage.ts <bundle.zip> <out dir> <firmware> <mod,mod,...>
import { mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { readBundle, sha256Hex } from "../../references/tinkerglass/host/core/src/bundle.ts";
import { makePlan } from "../../references/tinkerglass/host/core/src/plan.ts";

const [zip, out, firmware, list] = process.argv.slice(2);
if (!zip || !out || !firmware || !list) throw new Error("usage: stage.ts <bundle.zip> <out> <firmware> <mods>");

const bundle = await readBundle(new Uint8Array(readFileSync(zip)), "local");
const plan = await makePlan(bundle, { mods: list.split(","), bootStart: false }, firmware);
for (const w of plan.warnings) console.error(`warning: ${w}`);

rmSync(out, { recursive: true, force: true });
const root = join(out, plan.dir);
const manifest: string[] = [];
for (const f of plan.files) {
  if (await sha256Hex(f.data) !== f.entry.sha256) throw new Error(`hash mismatch: ${f.path}`);
  const p = join(root, f.path);
  mkdirSync(dirname(p), { recursive: true });
  writeFileSync(p, f.data);
  manifest.push(`${f.entry.mode} ${f.entry.sha256} ${f.path}`);
}
writeFileSync(join(root, "index"), plan.index);
manifest.push(`0644 ${await sha256Hex(new TextEncoder().encode(plan.index))} index`);
// for install.sh: the folder name, then "mode sha256 path" per file
writeFileSync(join(out, "dir"), plan.dir + "\n");
writeFileSync(join(out, "files"), manifest.join("\n") + "\n");
console.log(`${plan.dir}: ${plan.files.length} files, mods ${plan.mods.map((m) => m.manifest.id).join(" ")}`);
