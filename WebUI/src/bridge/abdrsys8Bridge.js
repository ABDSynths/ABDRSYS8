import { createUniversalSynthBridge } from '@abdsynths/shared/standalone-host';
import { PARAMETERS_SPEC } from '../contracts/registry.gen.js';

const INIT_OVERRIDES = {
  mixer_osc1_level: 200,
  mixer_osc2_level: 90,
  osc1_color: 64,
  filter_cutoff: 180,
  filter_resonance: 40,
  amp_level: 210,
  amp_attack: 8,
  amp_decay: 90,
  amp_sustain: 180,
  amp_release: 70,
  part_pan: 5,
};

export function createSynthBridge() {
  const defaultState = Object.fromEntries(
    PARAMETERS_SPEC.parameters.map((p) => [p.id, INIT_OVERRIDES[p.id] ?? p.default]),
  );
  const paramIndexMap = Object.fromEntries(
    PARAMETERS_SPEC.parameters.map((p, i) => [p.id, i]),
  );
  return createUniversalSynthBridge({
    descriptor: { typeId: 'sys8_synth', displayName: 'ABDRSYS8', supportsDrumMode: false },
    defaultState,
    paramIndexMap,
    factoryPresets: [
      'Init SYS-8', 'Super Saw Pad', 'Bright ACB Lead', 'Sub Punch Bass',
      'Reso Pluck', 'Hollow Square', 'Ambient Wash', 'Deep Poly Brass',
    ],
    wasmUrls: ['/wasm/abdrsys8_dsp.wasm'],
  });
}
