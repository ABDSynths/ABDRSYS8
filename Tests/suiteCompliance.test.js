import path from 'node:path';
import { runStandaloneSynthCertification } from '@abdsynths/shared/standalone-host/certification';
import manifest from '../synth.manifest.json';
import { createSynthBridge } from '../WebUI/src/bridge/abdrsys8Bridge.js';
import { mountStandaloneApp } from '../WebUI/src/main.js';

runStandaloneSynthCertification({
  synthRoot: path.resolve(import.meta.dirname, '..'),
  manifest,
  createBridge: createSynthBridge,
  mountApp: mountStandaloneApp,
  sampleParamKey: 'filter_cutoff',
  sampleParamValue: 120,
  expectedMinParams: 189,
  requireWasmBinary: true,
  allowEphemeral: false,
});
