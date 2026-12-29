import { describe, expect, it } from 'vitest';
import {
  encodeSys8EditBufferRq1, encodeSys8ParamDt1, encodeSys8PatchDump, parseSys8Sysex, rolandChecksum,
} from '../WebUI/src/ui/sys8SysexCodec.js';

describe('sys8SysexCodec', () => {
  it('encodes Cutoff 59 at 03 00 00 3A with nibbles 03 0B and Resonance at 03 00 00 3E', () => {
    const cut = encodeSys8ParamDt1('filter_cutoff', 59);
    expect(Array.from(cut.slice(0, 13))).toEqual([
      0xF0, 0x41, 0x10, 0x00, 0x00, 0x7E, 0x12,
      0x03, 0x00, 0x00, 0x3A, 0x03, 0x0B,
    ]);
    expect(cut[13]).toBe(rolandChecksum(cut.slice(7, 13)));
    expect(cut[14]).toBe(0xF7);

    const res = encodeSys8ParamDt1('filter_resonance', 128);
    expect(Array.from(res.slice(7, 13))).toEqual([0x03, 0x00, 0x00, 0x3E, 0x08, 0x00]);
  });

  it('round-trips a full SYSTEM-8 patch dump including bipolars, variations, and name', () => {
    const input = {
      lfo_wave: 2, lfo_variation: 3, osc1_wave: 4, osc1_variation: 2, osc1_coarse_tune: -5,
      osc2_fine_tune: -42, osc3_tune: -600, filter_cutoff: 144, filter_resonance: 92,
      filter_variation: 6, filter_env: 35, reverb_type: 4, reverb_time: 180,
      seq_step_length: 32, seq_gate: -20, master_tune: 442.0,
    };
    const dump = encodeSys8PatchDump(input, 'SYS8 Test Patch');
    const parsed = parseSys8Sysex(dump);
    expect(parsed.ok).toBe(true);
    expect(parsed.appliedCount).toBeGreaterThanOrEqual(105);
    expect(parsed.patchName).toBe('SYS8 Test Patch');
    expect(parsed.state.lfo_variation).toBe(3);
    expect(parsed.state.osc1_coarse_tune).toBe(-5);
    expect(parsed.state.osc2_fine_tune).toBe(-42);
    expect(parsed.state.osc3_tune).toBe(-600);
    expect(parsed.state.filter_cutoff).toBe(144);
    expect(parsed.state.filter_variation).toBe(6);
    expect(parsed.state.filter_env).toBe(35);
    expect(parsed.state.seq_step_length).toBe(32);
    expect(parsed.state.seq_gate).toBe(-20);
    expect(parsed.state.master_tune).toBeCloseTo(442.0, 1);
  });

  it('rejects bad checksums and builds 17-byte RQ1 requests', () => {
    const cut = encodeSys8ParamDt1('filter_cutoff', 100);
    cut[cut.length - 2] ^= 0x01;
    expect(parseSys8Sysex(cut).ok).toBe(false);

    const rq1 = encodeSys8EditBufferRq1();
    expect(rq1.length).toBe(17);
    expect(Array.from(rq1.slice(0, 11))).toEqual([0xF0, 0x41, 0x10, 0x00, 0x00, 0x7E, 0x11, 0x03, 0x00, 0x00, 0x00]);
    expect(rq1[16]).toBe(0xF7);
  });
});
