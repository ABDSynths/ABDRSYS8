import { Knob } from '@abdsynths/shared/components/Controls/Knob.js';
import { PARAMETERS_SPEC } from '../contracts/registry.gen.js';

const MACRO_IDS = [
  'filter_cutoff',
  'filter_resonance',
  'osc1_color',
  'osc1_cross_mod',
  'filter_env',
  'effects_depth',
  'delay_chorus_level',
  'reverb_level',
];

export function createSynthPanel(rootEl, bridge) {
  const el = document.createElement('section');
  el.className = 'abdrsys8-panel abd-kit-surface--framed';

  const hdr = document.createElement('div');
  hdr.className = 'abdrsys8-panel-header';
  const title = document.createElement('span');
  title.className = 'abdrsys8-panel-title';
  title.textContent = 'ABDRSYS8 · SYSTEM-8';
  const meta = document.createElement('span');
  meta.className = 'abdrsys8-panel-meta';
  meta.textContent = `${PARAMETERS_SPEC.parameters.length} params`;
  hdr.append(title, meta);
  el.appendChild(hdr);

  const grid = document.createElement('div');
  grid.className = 'abdrsys8-macros-grid';
  el.appendChild(grid);

  const byId = new Map(PARAMETERS_SPEC.parameters.map((p) => [p.id, p]));
  const knobs = MACRO_IDS.map((id) => byId.get(id)).filter(Boolean).map((p) => {
    const cell = document.createElement('div');
    cell.className = 'abd-kit-cell';
    grid.appendChild(cell);
    const span = Math.max(1e-6, p.max - p.min);
    const knob = new Knob(cell, {
      size: 56,
      label: p.shortName || p.name,
      value: (p.default - p.min) / span,
      format: (n) => Math.round(p.min + n * span).toString(),
      onChange: (n) => bridge?.setParam?.(p.id, p.min + n * span),
      onDragStart: () => bridge?.beginGesture?.(p.id),
      onDragEnd: () => bridge?.endGesture?.(p.id),
    });
    return { p, span, knob };
  });

  rootEl.appendChild(el);
  const syncFromBridge = () => {
    const st = bridge?.getState?.() || {};
    for (const k of knobs) {
      if (Number.isFinite(st[k.p.id])) k.knob.setValue((st[k.p.id] - k.p.min) / k.span, false);
    }
  };
  syncFromBridge();

  return {
    el,
    syncFromBridge,
    setLocale: () => {},
    destroy: () => {
      knobs.forEach((k) => k.knob.destroy?.());
      el.remove();
    },
  };
}
