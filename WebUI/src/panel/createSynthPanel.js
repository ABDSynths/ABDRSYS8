import { mountKitBlockGroup, UnitBindingScope } from '@abdsynths/shared/components/unit-kit';
import { SYS8_BLOCK_ROWS, SYS8_SUPRABLOCKS } from './sys8Blocks.js';
import { SYS8_UNIT_ID } from './sys8BlockDrawer.js';

const MONO_LABELS = ['POLY', 'MONO', 'UNISON'];

export function createSynthPanel(container, bridge, options = {}) {
  const scope = new UnitBindingScope();
  let locale = options.locale === 'en' ? 'en' : 'es';

  const faceplate = document.createElement('section');
  faceplate.className = 'sys8-faceplate';
  faceplate.innerHTML = `
    <header class="sys8-faceplate-header">
      <div class="sys8-faceplate-title-group">
        <span class="sys8-faceplate-badge">SYSTEM-8</span>
        <span class="sys8-faceplate-sub">8-VOICE ACB PLUG-OUT SYNTHESIZER</span>
      </div>
      <div class="sys8-faceplate-meta">
        <button type="button" class="abd-engine-btn sys8-mono-pill" data-action="cycle-mono">POLY</button>
        <button type="button" class="abd-engine-btn" data-action="import-s8p">IMPORT .S8P</button>
      </div>
    </header>`;
  container.appendChild(faceplate);

  const monoBtn = faceplate.querySelector('[data-action="cycle-mono"]');
  const importBtn = faceplate.querySelector('[data-action="import-s8p"]');

  const blockGroups = [];
  for (const row of SYS8_BLOCK_ROWS) {
    const grid = document.createElement('div');
    grid.className = 'abd-kit-grid abd-kit-grid--blocks sys8-blocks-grid';
    grid.dataset.row = row.row;
    faceplate.appendChild(grid);
    const grp = mountKitBlockGroup(grid, scope, bridge, row.sections, {
      unitId: options.unitId || SYS8_UNIT_ID,
      patchInstanceId: 'sys8',
      hostTarget: 'synth',
      suprablocks: SYS8_SUPRABLOCKS,
      locale,
      onOpenDrawer: options.onOpenDrawer,
    });
    grp.evaluateConditions(bridge?.getState?.() || {});
    blockGroups.push(grp);
  }

  monoBtn?.addEventListener('click', () => {
    const next = (Math.round(bridge?.getParam?.('mono') ?? 0) + 1) % 3;
    bridge?.beginGesture?.('mono');
    bridge?.setParam?.('mono', next);
    bridge?.endGesture?.('mono');
  });

  importBtn?.addEventListener('click', () => options.onImportS8p?.());

  const syncFromBridge = () => {
    const st = bridge?.getState?.() || {};
    scope.sync(st, bridge);
    for (const grp of blockGroups) grp.evaluateConditions(st);
    if (monoBtn) {
      const m = Math.max(0, Math.min(2, Math.round(st.mono ?? 0)));
      monoBtn.textContent = MONO_LABELS[m];
      monoBtn.setAttribute('aria-pressed', String(m !== 0));
    }
  };
  syncFromBridge();
  const unsub = bridge?.onStateChange?.(() => syncFromBridge());

  return {
    el: faceplate,
    syncFromBridge,
    setLocale: (nextLoc) => {
      locale = nextLoc === 'en' ? 'en' : 'es';
      for (const grp of blockGroups) grp.setLocale?.(locale);
    },
    destroy: () => {
      unsub?.();
      for (const grp of blockGroups) grp.destroy?.();
      scope.destroy?.();
      faceplate.remove();
    },
  };
}
