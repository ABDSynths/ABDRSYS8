import { PARAMETERS_SPEC } from '../contracts/registry.gen.js';

export const SYS8_SYSEX_HEADER = [0xF0, 0x41, 0x10, 0x00, 0x00, 0x7E];
const PATCH_NAME_ADDR = (0x03 << 21) | (0x01 << 7);

const parseAddr = (hex) => {
  const parts = String(hex || '').trim().split(/\s+/).map((x) => parseInt(x, 16) & 0x7F);
  if (parts.length !== 4 || parts.some(Number.isNaN)) return null;
  return (parts[0] << 21) | (parts[1] << 14) | (parts[2] << 7) | parts[3];
};

const WIDTH_8_PREFIXES = ['03 00 02', '03 00 03', '03 00 04', '05 01 00'];
const WIDTH_1_ADDRS = new Set([
  '00 00 00 00', '02 00 00 02', '05 01 20 00', '05 01 20 03',
  '05 01 30 00', '05 01 30 01', '05 01 30 02', '05 01 40 06',
  '05 01 60 00', '05 01 60 01', '05 01 60 02', '05 01 60 03', '05 01 70 00',
  '06 00 00 00', '06 00 00 01', '06 00 00 02', '06 00 00 03', '06 00 00 04',
]);

const PLUS1_IDS = new Set([
  'osc1_variation', 'osc2_variation', 'lfo_variation', 'filter_variation',
  'bend_range', 'seq_step_length', 'seq_first_step', 'seq_last_step',
]);
const MENU_HZ_IDS = new Set([
  'dlyhicut', 'dlyldmp', 'dlyldmpf', 'dlyhdmp', 'dlyhdmpf',
  'chlocut', 'chhicut', 'fllocut', 'reverb_low_cut', 'reverb_high_cut',
]);

function inferWidth(p) {
  if (p.sysexAddress === '05 01 20 06' || p.sysexAddress === '05 01 20 0E'
      || p.sysexAddress === '05 01 20 16' || p.sysexAddress === '05 01 20 1E') return 8;
  if (WIDTH_1_ADDRS.has(p.sysexAddress)) return 1;
  if (WIDTH_8_PREFIXES.some((pre) => p.sysexAddress.startsWith(pre))) return 8;
  return 2;
}

const SYSEX_ENTRIES = PARAMETERS_SPEC.parameters
  .filter((p) => p.sysexAddress && p.id !== 'patch_name' && p.id !== 'seq_step_data')
  .map((p) => ({ p, addr: parseAddr(p.sysexAddress), width: inferWidth(p) }))
  .filter((e) => e.addr !== null);

const ENTRY_BY_ID = new Map(SYSEX_ENTRIES.map((e) => [e.p.id, e]));

export function rolandChecksum(bytes) {
  let sum = 0;
  for (let i = 0; i < bytes.length; i += 1) sum += (bytes[i] & 0x7F);
  return (128 - (sum & 0x7F)) & 0x7F;
}

function busToHost(bus, p) {
  let v = bus;
  if (p.id === 'osc3_tune') v = ((bus - 128) * 1200) / 128;
  else if (p.type === 'bipolar') v = bus - 128;
  else if (PLUS1_IDS.has(p.id)) v = bus + 1;
  else if (p.id === 'osc1_coarse_tune' || p.id === 'osc2_coarse_tune') v = bus - 11;
  else if (p.id === 'octave_shift') v = bus | 0;
  else if (p.id === 'master_tune') v = 430 + bus * 0.1;
  else if (p.id === 'patch_tempo') v = 40 + bus * 0.1;
  else if (p.id === 'transpose') v = bus <= 6 ? bus : bus - 12;
  else if (MENU_HZ_IDS.has(p.id)) v = p.min + (bus / 14) * (p.max - p.min);
  return Math.max(p.min, Math.min(p.max, v));
}

function hostToBus(host, p) {
  const c = Math.max(p.min, Math.min(p.max, Number(host) || 0));
  if (p.id === 'osc3_tune') return Math.max(0, Math.min(255, Math.round((c * 128) / 1200) + 128));
  if (p.type === 'bipolar') return Math.max(0, Math.min(255, Math.round(c) + 128));
  if (PLUS1_IDS.has(p.id)) return Math.max(0, Math.round(c) - 1);
  if (p.id === 'osc1_coarse_tune' || p.id === 'osc2_coarse_tune') return Math.max(0, Math.min(22, Math.round(c) + 11));
  if (p.id === 'octave_shift') return Math.round(c) | 0;
  if (p.id === 'master_tune') return Math.max(0, Math.min(200, Math.round((c - 430) * 10)));
  if (p.id === 'patch_tempo') return Math.max(0, Math.min(2600, Math.round((c - 40) * 10)));
  if (p.id === 'transpose') { const iv = Math.round(c); return iv >= 0 ? iv : iv + 12; }
  if (MENU_HZ_IDS.has(p.id)) return Math.max(0, Math.min(14, Math.round(((c - p.min) / (p.max - p.min || 1)) * 14)));
  return Math.max(0, Math.round(c));
}

function buildDt1Frame(addr, payload, deviceId = 0x10) {
  const body = [
    (addr >> 21) & 0x7F, (addr >> 14) & 0x7F, (addr >> 7) & 0x7F, addr & 0x7F,
    ...payload,
  ];
  return new Uint8Array([0xF0, 0x41, deviceId & 0x7F, 0x00, 0x00, 0x7E, 0x12, ...body, rolandChecksum(body), 0xF7]);
}

export function encodeSys8ParamDt1(paramId, value, deviceId = 0x10) {
  const entry = ENTRY_BY_ID.get(paramId);
  if (!entry) return null;
  const bus = hostToBus(value, entry.p);
  const payload = [];
  if (entry.width === 1) payload.push(bus & 0x7F);
  else if (entry.width === 2) payload.push((bus >> 4) & 0x0F, bus & 0x0F);
  else for (let i = 7; i >= 0; i -= 1) payload.push((bus >>> (i * 4)) & 0x0F);
  return buildDt1Frame(entry.addr, payload, deviceId);
}

export function encodeSys8PatchDump(state = {}, patchName = 'ABDRSYS8 Patch', deviceId = 0x10) {
  const frames = [];
  const padded = String(patchName || 'ABDRSYS8 Patch').slice(0, 16).padEnd(16, ' ');
  const namePayload = [];
  for (let i = 0; i < 16; i += 1) {
    const ch = padded.charCodeAt(i) & 0x7F;
    namePayload.push((ch >> 4) & 0x0F, ch & 0x0F);
  }
  frames.push(buildDt1Frame(PATCH_NAME_ADDR, namePayload, deviceId));
  for (const { p } of SYSEX_ENTRIES) {
    const val = state[p.id] ?? p.default;
    const f = encodeSys8ParamDt1(p.id, val, deviceId);
    if (f) frames.push(f);
  }
  const total = frames.reduce((acc, f) => acc + f.length, 0);
  const out = new Uint8Array(total);
  let off = 0;
  for (const f of frames) { out.set(f, off); off += f.length; }
  return out;
}

export function encodeSys8EditBufferRq1(deviceId = 0x10) {
  const body = [0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00];
  return new Uint8Array([0xF0, 0x41, deviceId & 0x7F, 0x00, 0x00, 0x7E, 0x11, ...body, rolandChecksum(body), 0xF7]);
}

export function parseSys8Sysex(input) {
  const bytes = input instanceof Uint8Array ? input : new Uint8Array(input instanceof ArrayBuffer ? input : input?.buffer || 0);
  if (bytes.length < 14) return { ok: false, error: 'SysEx too short', appliedCount: 0, framesCount: 0, state: {} };
  const state = {};
  let appliedCount = 0;
  let framesCount = 0;
  let patchName = '';

  for (let i = 0; i < bytes.length; i += 1) {
    if (bytes[i] !== 0xF0) continue;
    let end = i + 1;
    while (end < bytes.length && bytes[end] !== 0xF7) end += 1;
    if (end >= bytes.length) break;
    const frame = bytes.subarray(i, end + 1);
    i = end;
    if (frame.length < 14 || frame[1] !== 0x41 || frame[3] !== 0x00 || frame[4] !== 0x00 || frame[5] !== 0x7E || frame[6] !== 0x12) continue;
    const body = frame.subarray(7, frame.length - 2);
    if (frame[frame.length - 2] !== rolandChecksum(body)) continue;
    framesCount += 1;
    const baseAddr = (body[0] << 21) | (body[1] << 14) | (body[2] << 7) | body[3];
    const payload = body.subarray(4);
    if (baseAddr <= PATCH_NAME_ADDR && baseAddr + payload.length >= PATCH_NAME_ADDR + 32) {
      const off = PATCH_NAME_ADDR - baseAddr;
      let nm = '';
      for (let c = 0; c < 16; c += 1) nm += String.fromCharCode(((payload[off + c * 2] & 0x0F) << 4) | (payload[off + c * 2 + 1] & 0x0F));
      patchName = nm.trimEnd();
    }
    for (const { p, addr, width } of SYSEX_ENTRIES) {
      if (addr < baseAddr || addr + width > baseAddr + payload.length) continue;
      const off = addr - baseAddr;
      let bus = 0;
      if (width === 1) bus = payload[off] & 0x7F;
      else if (width === 2) bus = ((payload[off] & 0x0F) << 4) | (payload[off + 1] & 0x0F);
      else for (let k = 0; k < 8; k += 1) bus = (bus << 4) | (payload[off + k] & 0x0F);
      state[p.id] = busToHost(bus, p);
      appliedCount += 1;
    }
  }
  if (framesCount === 0) return { ok: false, error: 'No valid Roland SYSTEM-8 DT1 frames found', appliedCount: 0, framesCount: 0, state: {} };
  return { ok: true, appliedCount, framesCount, patchName, state };
}
