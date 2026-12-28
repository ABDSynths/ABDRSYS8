# ABDRSYS8

Roland SYSTEM-8 PLUG-OUT ACB Synthesizer — C++20 Zero-JUCE (`CLAP` / `VST3` / `AUv2` / `Standalone` / `WASM`).

## Paso 0 — SDKs y Bancos (`WORKING FOLDER`)

1. En un clon limpio de `ABDShared`, poblar los 7 SDKs fijados:
   ```bash
   node ../ABDShared/Scripts/ci/bootstrap_ci_workspace.mjs --skip-workspace
   ```
2. Hidratar bancos si aplica (o verificar con `--check`):
   ```bash
   node ../ABDShared/Scripts/abd-tools.mjs banks:hydrate --product abdrsys8
   ```

## Build

```bat
build.bat
```
