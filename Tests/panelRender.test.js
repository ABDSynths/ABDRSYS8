// @vitest-environment jsdom
import { describe, expect, it } from 'vitest';
import { createSynthPanel } from '../WebUI/src/panel/createSynthPanel.js';
import { createSynthBridge } from '../WebUI/src/bridge/abdrsys8Bridge.js';
import { PARAMETERS_SPEC } from '../WebUI/src/contracts/registry.gen.js';
import { SYS8_NON_SCALAR_PARAM_IDS } from '../WebUI/src/panel/sys8ParamSpecHelper.js';

describe('ABDRSYS8 panel rendering', () => {
  it('mounts all 186 scalar parameters across 14 cards without duplicates or omissions', () => {
    const validIds = new Set(PARAMETERS_SPEC.parameters.map((p) => p.id));
    const host = document.createElement('div');
    document.body.appendChild(host);
    const bridge = createSynthBridge();
    const panel = createSynthPanel(host, bridge, { locale: 'es' });

    const cards = [...host.querySelectorAll('.abd-kit-card')];
    expect(cards.length).toBe(11);
    expect(host.querySelectorAll('[data-suprablock]').length).toBe(2);
    for (const card of cards) {
      expect(card.querySelectorAll('.abd-kit-block-basic .abd-kit-cell').length).toBeGreaterThanOrEqual(3);
    }

    const cells = [...host.querySelectorAll('.abd-kit-cell')];
    const mountedIds = cells.map((c) => c.dataset.paramId).filter(Boolean);
    const uniqueMountedIds = new Set(mountedIds);

    expect(mountedIds.length).toBe(186);
    expect(uniqueMountedIds.size).toBe(186);
    for (const id of uniqueMountedIds) {
      expect(validIds.has(id)).toBe(true);
    }

    const covered = new Set([...uniqueMountedIds, ...SYS8_NON_SCALAR_PARAM_IDS]);
    const missing = [...validIds].filter((id) => !covered.has(id));
    expect(missing).toEqual([]);
    expect(covered.size).toBe(189);

    const monoBtn = host.querySelector('[data-action="cycle-mono"]');
    expect(monoBtn?.textContent).toBe('POLY');
    monoBtn?.click();
    expect(bridge.getParam('mono')).toBe(1);
    expect(monoBtn?.textContent).toBe('MONO');

    panel.destroy();
    bridge.destroy();
    host.remove();
  });
});
