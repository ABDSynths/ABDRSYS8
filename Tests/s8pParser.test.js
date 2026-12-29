import { describe, expect, it } from 'vitest';
import { parseS8pBank } from '../WebUI/src/ui/s8pParser.js';

function makeSyntheticS8p() {
  const stride = 16808;
  const total = 0xC90 + 64 * stride;
  const buf = new ArrayBuffer(total);
  const view = new DataView(buf);
  const bytes = new Uint8Array(buf);
  const writeStr = (off, s) => { for (let i = 0; i < s.length; i += 1) bytes[off + i] = s.charCodeAt(i); };

  writeStr(0, 'S8P ');
  writeStr(0x30, 'NAME');
  writeStr(0x450, 'PLG ');
  writeStr(0xC70, 'PATs');
  view.setUint32(0xC70 + 16, 64, true);
  view.setUint32(0xC70 + 20, stride, true);

  writeStr(0x50, 'KY FM Chorus EP ');
  writeStr(0x470 + 16, 'SYSTEM-8');

  const base = 0xC90;
  view.setUint32(base + 7 * 4, 3, true);    // osc1_wave = 3 (S-SAW)
  view.setUint32(base + 29 * 4, 196, true); // filter_cutoff = 196
  view.setUint32(base + 45 * 4, 98, true);  // reverb_level = 98
  view.setUint32(base + 50 * 4, 2, true);   // mono = 2 (UNISON)
  view.setUint32(base + 412 + 11 * 4, 1, true); // osc1_variation = 2 (Block B index 11)
  view.setUint32(base + 240, 185, true);        // amp_level = 185 (w60)
  return buf;
}

describe('s8pParser', () => {
  it('parses valid .s8p bank header, 64 patches, and Block A/B parameters', () => {
    const res = parseS8pBank(makeSyntheticS8p());
    expect(res.ok).toBe(true);
    expect(res.patches).toHaveLength(64);
    expect(res.patches[0].name).toBe('KY FM Chorus EP');
    expect(res.patches[0].model).toBe('SYSTEM-8');
    expect(res.patches[0].state.osc1_wave).toBe(3);
    expect(res.patches[0].state.osc1_variation).toBe(2);
    expect(res.patches[0].state.filter_cutoff).toBe(196);
    expect(res.patches[0].state.reverb_level).toBe(98);
    expect(res.patches[0].state.mono).toBe(2);
    expect(res.patches[0].state.amp_level).toBe(185);
  });

  it('rejects invalid magic or truncated buffers', () => {
    expect(parseS8pBank(new ArrayBuffer(64)).ok).toBe(false);
    const bad = new ArrayBuffer(0x1000);
    expect(parseS8pBank(bad).ok).toBe(false);
  });
});
