/**
 * Pure JS parser for Roland SYSTEM-8 .s8p bank files (S8P_LAYOUT.md + SYSEX_MAP.md).
 */

const BLOCK_A_KEYS = [
  'lfo_wave', 'lfo_fade_time', 'lfo_rate', 'lfo_pitch', 'lfo_filter', 'lfo_amp', 'lfo_key_trig',
  'osc1_wave', 'osc1_color', 'osc1_mod', 'osc1_octave', 'osc1_cross_mod',
  'osc2_wave', 'osc2_color', 'osc2_mod', 'osc2_octave', 'osc2_fine_tune', 'osc2_ring', 'osc2_sync', 'osc2_coarse_tune',
  'mixer_osc1_level', 'mixer_osc2_level', 'mixer_osc3_level', 'mixer_noise_level', null, 'mixer_noise_type',
  'pitch_env_amount', 'pitch_env_attack', 'pitch_env_decay',
  'filter_cutoff', null, 'filter_resonance', 'hpf_cutoff', 'filter_env',
  'filter_attack', 'filter_decay', 'filter_sustain', 'filter_release', 'filter_key',
  'amp_attack', 'amp_decay', 'amp_sustain', 'amp_release', 'amp_tone',
  'effects_depth', 'reverb_level', 'delay_chorus_level', 'delay_chorus_time',
  'portamento_time', 'legato', 'mono', 'bend_range',
];

// Block B starts at offset +412 (w103): index 0..24 relative to blkB.
const BLOCK_B_MAP = [
  [3, 'condition', 'bi255'],
  [4, 'bend_gain', 'raw'],
  [5, 'bend_sens_pitch', 'raw'],
  [6, 'bend_sens_filter', 'raw'],
  [7, 'mod_sens_pitch', 'raw'],
  [8, 'mod_sens_filter', 'raw'],
  [9, 'lfo_variation', 'var3'],
  [10, 'lfo_trig_env', 'bool'],
  [11, 'osc1_variation', 'var4'],
  [12, 'osc1_coarse_tune', 'coarse'],
  [13, 'osc1_fine_tune', 'bi255'],
  [14, 'osc2_variation', 'var4'],
  [15, 'osc3_wave', 'raw'],
  [16, 'osc3_color', 'raw'],
  [17, 'osc3_tune', 'bi255'],
  [18, 'filter_variation', 'var8'],
  [19, 'filter_type', 'raw'],
  [20, 'effects_type', 'raw'],
  [21, 'effects_tone', 'raw'],
  [22, 'delay_chorus_type', 'raw'],
  [23, 'reverb_type', 'raw'],
  [24, 'reverb_time', 'raw'],
];

const BI255_KEYS = new Set([
  'lfo_pitch', 'lfo_filter', 'lfo_amp', 'osc2_fine_tune',
  'pitch_env_amount', 'filter_env', 'filter_key', 'amp_tone',
]);

function readAscii(bytes, offset, len) {
  let out = '';
  for (let i = 0; i < len; i += 1) {
    const ch = bytes[offset + i];
    if (ch === 0) break;
    out += String.fromCharCode(ch);
  }
  return out.trimEnd();
}

function mapBlockValue(key, rawU32, mode = 'auto') {
  const val = rawU32 >>> 0;
  if (mode === 'coarse' || key === 'osc1_coarse_tune' || key === 'osc2_coarse_tune') {
    return Math.max(-11, Math.min(11, val - 11));
  }
  if (key === 'bend_range') return Math.max(1, Math.min(24, val + 1));
  if (mode === 'var3') return Math.max(1, Math.min(3, val + 1));
  if (mode === 'var4') return Math.max(1, Math.min(4, val + 1));
  if (mode === 'var8') return Math.max(1, Math.min(8, val + 1));
  if (key === 'osc3_tune') {
    return Math.max(-1200, Math.min(1200, Math.round(((Math.min(255, val) - 128) * 1200) / 128)));
  }
  if (mode === 'bi255' || BI255_KEYS.has(key)) {
    return Math.max(-128, Math.min(127, Math.min(255, val) - 128));
  }
  if (mode === 'bool') return val >= 1 ? 1 : 0;
  return val;
}

export function parseS8pBank(input) {
  const buf = input instanceof ArrayBuffer ? input : input?.buffer;
  if (!buf || buf.byteLength < 0xC90) return { ok: false, error: 'Buffer too small for .s8p', patches: [] };
  const view = new DataView(buf);
  const bytes = new Uint8Array(buf);
  if (readAscii(bytes, 0, 4) !== 'S8P') return { ok: false, error: 'Invalid S8P magic', patches: [] };

  const nameOff = 0x50;
  const plgOff = 0x470;
  const patsOff = 0xC90;
  const patStride = view.getUint32(0xC70 + 20, true) || 16808;
  const patCount = Math.min(64, view.getUint32(0xC70 + 16, true) || 64);
  if (patsOff + patCount * patStride > buf.byteLength) {
    return { ok: false, error: 'Truncated PATs section', patches: [] };
  }

  const patches = [];
  for (let i = 0; i < patCount; i += 1) {
    const base = patsOff + i * patStride;
    const name = readAscii(bytes, nameOff + i * 16, 16) || `Patch ${i + 1}`;
    const model = readAscii(bytes, plgOff + i * 32 + 16, 8) || 'SYSTEM-8';
    const state = {};
    for (let w = 0; w < BLOCK_A_KEYS.length; w += 1) {
      const k = BLOCK_A_KEYS[w];
      if (!k) continue;
      state[k] = mapBlockValue(k, view.getUint32(base + w * 4, true));
    }
    state.tempo_sync = view.getUint32(base + 212, true) >= 1 ? 1 : 0;
    state.amp_level = Math.min(255, view.getUint32(base + 240, true) || 210);
    state.arp_on_off = view.getUint32(base + 324, true) >= 1 ? 1 : 0;
    state.arp_type = Math.max(0, Math.min(5, view.getUint32(base + 328, true)));
    state.arp_step = Math.max(0, Math.min(5, view.getUint32(base + 332, true)));
    state.octave_shift = Math.max(-3, Math.min(3, view.getInt32(base + 344, true)));
    state.key_hold = view.getUint32(base + 348, true) >= 1 ? 1 : 0;

    const blkB = base + 412;
    for (const [wIdx, k, mode] of BLOCK_B_MAP) {
      state[k] = mapBlockValue(k, view.getUint32(blkB + wIdx * 4, true), mode);
    }
    patches.push({ index: i, name, model, state });
  }
  return { ok: true, bankName: readAscii(bytes, 16, 16) || 'SYSTEM-8 Bank', patches };
}
