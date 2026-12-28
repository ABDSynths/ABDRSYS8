import '@abdsynths/midi-keyb/keyboard.css';
import { createKeyboard } from '@abdsynths/midi-keyb';
import '@abdsynths/shared/styles';
import './styles/abdrsys8-standalone.css';
import { mountStandaloneSynthApp } from '@abdsynths/shared/standalone-host';
import manifest from '../../synth.manifest.json';
import { PARAMETERS_SPEC } from './contracts/registry.gen.js';
import { createSynthBridge } from './bridge/abdrsys8Bridge.js';
import { createSynthPanel } from './panel/createSynthPanel.js';
import * as i18n from './i18n/index.js';

export async function mountStandaloneApp(rootEl, options = {}) {
  const app = await mountStandaloneSynthApp(rootEl, {
    manifest,
    createBridge: createSynthBridge,
    createPanel: createSynthPanel,
    parameters: PARAMETERS_SPEC.parameters,
    i18n,
    maxVoices: 8,
    aboutRepo: 'ajabadia/ABDRSYS8',
    aboutVersion: '0.1.0',
    keyboardSpecs: {
      footerClass: 'sys8-keyboard-footer',
      createKeyboardFn: (o) => createKeyboard(o),
    },
    randomizeParams: [
      { key: 'filter_cutoff', min: 20, max: 240, step: 1 },
      { key: 'filter_resonance', min: 0, max: 200, step: 1 },
      { key: 'osc1_color', min: 0, max: 255, step: 1 },
    ],
    options,
  });
  document.getElementById('abd-boot-splash')?.remove();
  return app;
}

if (typeof document !== 'undefined' && document.getElementById('app')) {
  void mountStandaloneApp(document.getElementById('app'));
}
