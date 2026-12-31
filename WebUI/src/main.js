import '@abdsynths/midi-keyb/keyboard.css';
import { createKeyboard } from '@abdsynths/midi-keyb';
import '@abdsynths/shared/styles';
import './styles/abdrsys8-standalone.css';
import { mountStandaloneSynthApp } from '@abdsynths/shared/standalone-host';
import rolandSystem8Contract from '@abdsynths/shared/contracts/roland_system8.json';
import manifest from '../../synth.manifest.json';
import { PARAMETERS_SPEC } from './contracts/registry.gen.js';
import { createSynthBridge } from './bridge/abdrsys8Bridge.js';
import { createSys8BlockDrawer, SYS8_UNIT_ID } from './panel/sys8BlockDrawer.js';
import { createSynthPanel } from './panel/createSynthPanel.js';
import * as i18n from './i18n/index.js';

function triggerS8pImport(bridge) {
  if (typeof document === 'undefined') return;
  const input = document.createElement('input');
  input.type = 'file';
  input.accept = '.s8p,.syx';
  input.onchange = async () => {
    const file = input.files?.[0];
    if (!file) return;
    const buf = await file.arrayBuffer();
    if (file.name.toLowerCase().endsWith('.syx')) await bridge?.importSysexBytes?.(buf);
    else await bridge?.importS8pBytes?.(buf, file.name);
  };
  input.click();
}

function triggerSyxExport(bridge) {
  if (typeof document === 'undefined') return;
  const bytes = bridge?.exportSysexBytes?.();
  if (!bytes?.length) return;
  const blob = new Blob([bytes], { type: 'application/octet-stream' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = `${(bridge.getPresetName?.() || 'ABDRSYS8').replace(/[^a-z0-9_-]+/gi, '_')}.syx`;
  a.click();
  URL.revokeObjectURL(url);
}

export async function mountStandaloneApp(rootEl, options = {}) {
  let drawer = null;
  let localeRef = 'es';
  const app = await mountStandaloneSynthApp(rootEl, {
    manifest,
    createBridge: createSynthBridge,
    createPanel: (el, br, opts) => {
      localeRef = opts.locale || 'es';
      drawer = createSys8BlockDrawer(br, () => localeRef, () => app?.panel?.syncFromBridge?.());
      return createSynthPanel(el, br, {
        ...opts,
        unitId: SYS8_UNIT_ID,
        onOpenDrawer: (spec, api, inst) => drawer.openBlock(spec, api, inst),
        onImportS8p: () => triggerS8pImport(br),
      });
    },
    openBankModal: (opts) => import('./ui/bankSetup.js').then((m) => m.openSys8UnifiedBankModal(opts)),
    hardwareContract: rolandSystem8Contract,
    parameters: PARAMETERS_SPEC.parameters,
    i18n,
    maxVoices: 8,
    aboutRepo: 'ABDSynths/ABDRSYS8',
    aboutVersion: '0.1.0',
    keyboardSpecs: {
      footerClass: 'sys8-keyboard-footer',
      createKeyboardFn: (o) => createKeyboard(o),
      volumeSpec: { key: 'amp_level', label: 'Level', labelEs: 'Nivel', min: 0, max: 255, defaultValue: 210 },
    },
    randomizeParams: [
      { key: 'filter_cutoff', min: 20, max: 240, step: 1 },
      { key: 'filter_resonance', min: 0, max: 200, step: 1 },
      { key: 'osc1_color', min: 0, max: 255, step: 1 },
    ],
    extraActions: (action, _val, { bridge }) => {
      if (action === 'importSyx') { triggerS8pImport(bridge); return true; }
      if (action === 'exportSyx') { triggerSyxExport(bridge); return true; }
      if (action === 'openWorkspaceBackup') {
        void import('./ui/bankSetup.js').then((m) => m.openSys8UnifiedBankModal({ bridge, locale: localeRef, openBackupOnMount: true }));
        return true;
      }
      if (action === 'factoryReset') { void bridge.loadFactoryPreset?.(0); return true; }
      return false;
    },
    options,
  });
  document.getElementById('abd-boot-splash')?.remove();
  if (!app) return null;
  const origDestroy = app.destroy;
  app.destroy = () => { drawer?.destroy?.(); origDestroy?.(); };
  return app;
}

if (typeof document !== 'undefined' && document.getElementById('app')) {
  void mountStandaloneApp(document.getElementById('app'));
}
