# Roadmap — ABDRSYS8

- [x] Thin-Shell C++20 + WebUI + WASM + CI scaffold
- [x] SYSEX_MAP.md (114 addresses from VST Script.xml + community Excel) & S8P_LAYOUT.md
- [x] C++20 ACB engine (`Sys8Patch.h`, `ABDRSYS8VoiceBlueprint.h` reusing `Sys1mOscillator`, `Sys1mAcbFilter`, `Sys1mDelayReverb`)
- [x] UnitKit v3 faceplate (`sys8Blocks.js`), `.s8p` bank parser (`s8pParser.js`), WASM (`abdrsys8_dsp.wasm`) & `Tests/fixtures/golden_audio.json` (`Tier1Gate` 18/18 PASS)
- [ ] Verify 189-parameter contract against hardware dumps & incorporate `SYSEX_MAP.md` into `ABDShared/Contracts/`
- [ ] Model SYSTEM-8-exclusive filter variations (Side Band, JUPITER-8, Formant, Harmonics), 2/5-op FM, Dual/Resonanced LFO & Vocoder
- [ ] Promote Dual-Host engine to `ABDShared/Code/SynthEngines/` & `ABDMCX0X`
