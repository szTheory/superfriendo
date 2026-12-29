// SPDX-License-Identifier: Apache-2.0
// web/check.mjs - compares the web module with the native reference run (web/native_ref.c) and derives the committed
// baselines from that native run. web/check.sh is its only caller. Node built-ins only.
//
//   check.mjs compare --module M.mjs --content ROM --video V --audio A --counts C
//                     [--first N --last N --mask M] [--save-in FILE] [--control]
//   check.mjs derive  --content ROM --video V --audio A --counts C [--battery FILE] --out FILE.json
//
// V, A and C are the files native_ref wrote: RGBA pictures, S16LE stereo at 32000 Hz, and the sample frames of each
// video frame. compare steps the module through libfuturo's bridge and requires, frame for frame, the same 32 kHz
// bytes, the same RGBA picture and the same 48000 Hz mono output as the resampler below gives for the native bytes.
// With --control it flips one byte of the native audio, then one of the native video, and passes only when each
// flip is reported. derive writes the hashes fp run --expect compares, from the native files alone: it never loads
// the module and never reads an fp report.
import { createHash } from "node:crypto";
import { readFileSync, writeFileSync } from "node:fs";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { parseArgs } from "node:util";

const FRAME_BYTES = 256 * 224 * 4;
const sha256 = bytes => createHash("sha256").update(bytes).digest("hex");

function die(message) {
  console.error(`check.mjs: ${message}`);
  process.exit(1);
}

const text = { type: "string" };
const { values: args, positionals } = parseArgs({
  allowPositionals: true,
  options: {
    module: text, content: text, video: text, audio: text, counts: text, first: text, last: text, mask: text,
    "save-in": text, battery: text, out: text, control: { type: "boolean" },
  },
});

function need(name) {
  if (!args[name]) die(`--${name} is required`);
  return args[name];
}

// The native run: every file must hold exactly the frames the counts name.
function readNative() {
  const counts = readFileSync(need("counts"), "utf8").trim().split("\n").map(Number);
  if (!counts.length || counts.some(count => !Number.isInteger(count) || count <= 0)) die("unreadable counts");
  const audio = readFileSync(need("audio"));
  const video = readFileSync(need("video"));
  if (audio.length !== counts.reduce((sum, count) => sum + count, 0) * 4) die("the audio length does not match");
  if (video.length !== counts.length * FRAME_BYTES) die("the video length does not match");
  return { counts, audio, video };
}

// 32000 -> 48000 Hz by integer linear interpolation, then the bridge's mono mix (L + R) / 2. Both divisions
// truncate toward zero, as C does. pos is the next output position after the previous input sample, in thirds.
function createResampler() {
  let pos = 0;
  let previousLeft = 0;
  let previousRight = 0;
  return bytes => {
    const out = [];
    for (let at = 0; at < bytes.length; at += 4) {
      const left = bytes.readInt16LE(at);
      const right = bytes.readInt16LE(at + 2);
      while (pos < 3) {
        const l = previousLeft + Math.trunc(((left - previousLeft) * pos) / 3);
        const r = previousRight + Math.trunc(((right - previousRight) * pos) / 3);
        out.push(Math.trunc((l + r) / 2));
        pos += 2;
      }
      pos -= 3;
      previousLeft = left;
      previousRight = right;
    }
    return out;
  };
}

// The 32 kHz bytes of each frame, in order.
function* nativeFrames({ counts, audio, video }) {
  let at = 0;
  for (let frame = 0; frame < counts.length; frame += 1) {
    yield {
      frame,
      count: counts[frame],
      sound: audio.subarray(at, at + counts[frame] * 4),
      picture: video.subarray(frame * FRAME_BYTES, (frame + 1) * FRAME_BYTES),
    };
    at += counts[frame] * 4;
  }
}

// One fresh module instance, loaded, with the save imported.
async function openModule(content) {
  const { default: create } = await import(pathToFileURL(resolve(need("module"))).href);
  const module = await create({});
  const copyIn = bytes => {
    const pointer = module._malloc(bytes.length);
    if (!pointer) die("no module memory");
    module.HEAPU8.set(bytes, pointer);
    return pointer;
  };
  const created = module._lfweb_create(0, 0);
  if (created !== 0) die(`create: status ${created}`);
  const loaded = module._lfweb_load(copyIn(content), content.length);
  if (loaded !== 0) die(`load: status ${loaded}`);
  if (args["save-in"]) {
    const save = readFileSync(args["save-in"]);
    // The bridge imports under the identity its last copy returned.
    const copied = module._lfweb_media_copy();
    if (copied !== 0) die(`media copy: status ${copied}`);
    const imported = module._lfweb_media_import(copyIn(save), save.length);
    if (imported !== 0) die(`media import: status ${imported}`);
  }
  return module;
}

// The first difference between the module and the native run, or null.
async function firstDifference(content, native, input) {
  const module = await openModule(content);
  const resample = createResampler();
  try {
    for (const { frame, count, sound, picture } of nativeFrames(native)) {
      const held = frame >= input.first && frame <= input.last ? input.mask : 0;
      const samples = module._lfweb_advance(held);
      if (samples < 0) die(`advance: ${samples} at frame ${frame}`);
      const staged = module._superfriendo_web_native_audio();
      const stagedFrames = module._superfriendo_web_native_audio_frames();
      if (stagedFrames !== count
          || !sound.equals(module.HEAPU8.subarray(staged, staged + stagedFrames * 4))) {
        return { kind: "native audio", frame };
      }
      const shown = module._lfweb_video();
      if (!picture.equals(module.HEAPU8.subarray(shown, shown + FRAME_BYTES))) return { kind: "video", frame };
      const expected = resample(sound);
      if (samples !== expected.length) return { kind: "resampled sample count", frame };
      const start = module._lfweb_audio() / 2;
      const actual = module.HEAP16.subarray(start, start + samples);
      if (expected.some((sample, index) => actual[index] !== sample)) return { kind: "resampled audio", frame };
    }
    return null;
  } finally {
    module._lfweb_destroy();
  }
}

async function compare() {
  const content = readFileSync(need("content"));
  const native = readNative();
  const input = {
    first: Number(args.first ?? 1), last: Number(args.last ?? 0), mask: Number(args.mask ?? 0),
  };
  if (!args.control) {
    const difference = await firstDifference(content, native, input);
    if (difference) die(`${difference.kind} differs at frame ${difference.frame}`);
    console.log(`check.mjs: ${native.counts.length} frames equal the native run`);
    return;
  }
  // One byte in the middle frame of each stream, each against a fresh module instance.
  const frame = Math.floor(native.counts.length / 2);
  const audioAt = native.counts.slice(0, frame).reduce((sum, count) => sum + count, 0) * 4;
  for (const [stream, at, kind] of [["audio", audioAt, "native audio"], ["video", frame * FRAME_BYTES, "video"]]) {
    const altered = Buffer.from(native[stream]);
    altered[at] ^= 1;
    const difference = await firstDifference(content, { ...native, [stream]: altered }, input);
    if (difference?.kind !== kind || difference.frame !== frame) {
      die(`a flipped byte of the native ${stream} was not reported (got ${JSON.stringify(difference)})`);
    }
    console.log(`check.mjs: a flipped byte of the native ${stream} is reported at frame ${frame}`);
  }
}

// The fields fp run --expect compares, in a fixed order. video: SHA-256 of the newline-joined SHA-256 of each
// RGBA picture. audio: SHA-256 of the whole 48000 Hz mono S16LE stream.
function derive() {
  const content = readFileSync(need("content"));
  const native = readNative();
  const resample = createResampler();
  const pictures = [];
  const audio = createHash("sha256");
  for (const { sound, picture } of nativeFrames(native)) {
    pictures.push(sha256(picture));
    const samples = resample(sound);
    const bytes = Buffer.alloc(samples.length * 2);
    samples.forEach((sample, index) => bytes.writeInt16LE(sample, index * 2));
    audio.update(bytes);
  }
  const baseline = {
    content: { sha256: sha256(content) },
    video: { hash: sha256(pictures.join("\n")) },
    audio: { hash: audio.digest("hex") },
    ...(args.battery && { battery: { hash: sha256(readFileSync(args.battery)) } }),
  };
  writeFileSync(need("out"), `${JSON.stringify(baseline, null, 2)}\n`);
}

if (positionals.length === 1 && positionals[0] === "compare") await compare();
else if (positionals.length === 1 && positionals[0] === "derive") derive();
else die("usage: check.mjs compare|derive ...");
