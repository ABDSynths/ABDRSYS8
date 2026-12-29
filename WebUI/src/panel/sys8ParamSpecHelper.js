import { WAVEFORM_GLYPHS, EXTENDED_WAVEFORM_GLYPHS } from '@abdsynths/shared/components/waveforms.js';
import { PARAMETERS_SPEC } from '../contracts/registry.gen.js';

export const SYS8_NON_SCALAR_PARAM_IDS = Object.freeze(['patch_name', 'perf_name', 'seq_step_data']);

const LOOKUP = new Map(PARAMETERS_SPEC.parameters.map((p) => [p.id, p]));

const OSC_WAVES = [
  { value: 0, label: 'SAW', glyph: WAVEFORM_GLYPHS[2] },
  { value: 1, label: 'SQR', glyph: WAVEFORM_GLYPHS[4] },
  { value: 2, label: 'TRI', glyph: WAVEFORM_GLYPHS[1] },
  { value: 3, label: 'S-SAW', glyph: EXTENDED_WAVEFORM_GLYPHS.supersaw },
  { value: 4, label: 'S-SQR', glyph: EXTENDED_WAVEFORM_GLYPHS.supersqr },
  { value: 5, label: 'S-TRI', glyph: EXTENDED_WAVEFORM_GLYPHS.supertri },
];

const OSC3_WAVES = [
  { value: 0, label: 'SIN-2' }, { value: 1, label: 'SIN-1' }, { value: 2, label: 'SIN 0' },
  { value: 3, label: 'TRI-2' }, { value: 4, label: 'TRI-1' }, { value: 5, label: 'TRI 0' },
];

const LFO_WAVES = [
  { value: 0, label: 'SIN', glyph: WAVEFORM_GLYPHS[0] },
  { value: 1, label: 'TRI', glyph: WAVEFORM_GLYPHS[1] },
  { value: 2, label: 'SAW', glyph: WAVEFORM_GLYPHS[2] },
  { value: 3, label: 'SQR', glyph: WAVEFORM_GLYPHS[4] },
  { value: 4, label: 'S&H', glyph: WAVEFORM_GLYPHS[5] },
  { value: 5, label: 'RND', glyph: EXTENDED_WAVEFORM_GLYPHS.chaos },
];

const VAR3 = [{ value: 1, label: 'V1' }, { value: 2, label: 'V2' }, { value: 3, label: 'V3' }];
const VAR4 = [{ value: 1, label: 'V1' }, { value: 2, label: 'V2' }, { value: 3, label: 'V3' }, { value: 4, label: 'V4' }];
const VAR8 = Array.from({ length: 8 }, (_, i) => ({ value: i + 1, label: `V${i + 1}` }));

const CUSTOM_CHOICES = {
  osc1_wave: OSC_WAVES,
  osc2_wave: OSC_WAVES,
  osc3_wave: OSC3_WAVES,
  lfo_wave: LFO_WAVES,
  lfo_variation: VAR3,
  osc1_variation: VAR4,
  osc2_variation: VAR4,
  filter_variation: VAR8,
};

export const sp = (id, extra = {}) => {
  const p = LOOKUP.get(id);
  if (!p) return { key: id, ...extra };
  const choiceList = CUSTOM_CHOICES[id] || p.choices;
  const isChoice = p.type === 'choice' || Boolean(CUSTOM_CHOICES[id]);
  const role = isChoice ? 'choice' : (p.type === 'boolean' ? 'boolean' : 'continuous');
  const discreteOpts = isChoice
    ? (choiceList && choiceList.length > 6 && id !== 'filter_variation' ? { kind: 'select' } : { kind: 'segmented', compact: true })
    : {};
  return {
    key: p.id, label: p.shortName || p.name, role, ...discreteOpts,
    min: p.min, max: p.max, defaultValue: p.default,
    unit: p.unit === 'enum' ? '' : (p.unit || ''),
    bipolar: p.type === 'bipolar',
    choices: choiceList,
    intStep: p.type === 'integer', ...extra,
  };
};

const mapList = (ids = []) => ids.map((item) => (Array.isArray(item) ? sp(item[0], item[1]) : sp(item)));

export const sec = (id, title, titleEs, basicIds, expandedIds = []) => ({
  id, title, titleEs,
  basic: mapList(basicIds),
  expanded: mapList(expandedIds),
});
