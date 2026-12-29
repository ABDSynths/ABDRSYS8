import { createUniversalSynthBridge } from '@abdsynths/shared/standalone-host';
import { PARAMETERS_SPEC } from '../contracts/registry.gen.js';
import { parseS8pBank } from '../ui/s8pParser.js';
import {
  encodeSys8EditBufferRq1, encodeSys8ParamDt1, encodeSys8PatchDump, parseSys8Sysex,
} from '../ui/sys8SysexCodec.js';

const SYS8_FACTORY_NAMES = [
  'Init SYS-8', 'SYS-8 Poly Brass', 'Juno-106 Strings', 'Jupiter-8 Pad',
  'JX-3P Metallic Sync', 'FM Electric Keys', 'SideBand Sweep Pad', 'Formant Vocal Choir',
  'Unison Reese Bass', 'Acid Mono Squelch', 'Cross-Mod Bell', '8-Voice Dream Harp',
  'Sub-3 Deep Organ', 'Crusher Grit Lead', 'Harmonic Glass', 'Phaser Poly Clav',
];

const INIT_OVERRIDES = {
  osc1_octave: 3, osc2_octave: 3,
  mixer_osc1_level: 200, mixer_osc2_level: 90,
  osc1_color: 64, osc2_color: 64,
  lfo_rate: 84,
  filter_cutoff: 180, filter_resonance: 40, filter_env: 24,
  filter_attack: 4, filter_decay: 90, filter_sustain: 140, filter_release: 75,
  amp_level: 210, amp_attack: 4, amp_decay: 90, amp_sustain: 180, amp_release: 70,
  delay_chorus_time: 96, reverb_type: 2, reverb_time: 128,
  part_pan: 5,
};

export function createSynthBridge() {
  const defaultState = Object.fromEntries(
    PARAMETERS_SPEC.parameters.map((p) => [p.id, INIT_OVERRIDES[p.id] ?? p.default]),
  );
  const paramIndexMap = Object.fromEntries(
    PARAMETERS_SPEC.parameters.map((p, i) => [p.id, i]),
  );
  let importedBank = null;

  return createUniversalSynthBridge({
    descriptor: { typeId: 'sys8_synth', displayName: 'ABDRSYS8', supportsDrumMode: false, supportsBankArchives: false },
    defaultState,
    paramIndexMap,
    factoryPresets: SYS8_FACTORY_NAMES,
    wasmUrls: ['/wasm/abdrsys8_dsp.wasm'],
    customMethods: ({ baseBridge }) => ({
      importS8pBytes: async (bytes, fileName = 'SYSTEM-8 Bank') => {
        const parsed = parseS8pBank(bytes);
        if (!parsed.ok || parsed.patches.length === 0) return { ok: false, error: parsed.error || 'Invalid .s8p' };
        importedBank = { bankName: parsed.bankName || fileName, patches: parsed.patches };
        const first = importedBank.patches[0];
        await baseBridge.setStateJson(JSON.stringify({
          params: { ...defaultState, ...first.state },
          presetName: first.name,
        }));
        return { ok: true, count: importedBank.patches.length, bankName: importedBank.bankName, firstPatch: first.name };
      },
      getImportedBank: () => importedBank,
      loadImportedS8pPatch: async (idx) => {
        const p = importedBank?.patches?.[idx];
        if (!p) return false;
        await baseBridge.setStateJson(JSON.stringify({
          params: { ...defaultState, ...p.state },
          presetName: p.name,
        }));
        return true;
      },
      applyBankPreset: async (preset) => {
        if (!preset?.params) return false;
        await baseBridge.setStateJson(JSON.stringify({
          params: { ...defaultState, ...preset.params },
          presetName: preset.name || 'SYSTEM-8 Patch',
        }));
        return true;
      },
      importSysexBytes: async (bytes) => {
        const parsed = parseSys8Sysex(bytes);
        if (!parsed.ok || parsed.appliedCount === 0) return { ok: false, error: parsed.error || 'Invalid .syx' };
        await baseBridge.setStateJson(JSON.stringify({
          params: { ...defaultState, ...parsed.state },
          presetName: parsed.patchName || 'Imported SysEx',
        }));
        return { ok: true, appliedCount: parsed.appliedCount, patchName: parsed.patchName };
      },
      exportSysexBytes: () => {
        const st = baseBridge.getState();
        return encodeSys8PatchDump(st, baseBridge.getPresetName?.() || 'ABDRSYS8 Patch');
      },
      encodeParamSysEx: (id, val, devId = 0x10) => encodeSys8ParamDt1(id, val, devId),
      buildEditBufferRq1: (devId = 0x10) => encodeSys8EditBufferRq1(devId),
    }),
  });
}
