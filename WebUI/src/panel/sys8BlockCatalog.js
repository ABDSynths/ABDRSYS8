/**
 * ABDRSYS8 — WebUI/src/panel/sys8BlockCatalog.js
 * Re-exports SSOT atomic blocks, suprablocks, exposeIn ports & CDD lookup from ABDShared.
 */

export {
  SYS8_CDD_LOOKUP,
  SYS8_OUT_PORTS,
  SYS8_IN_PORTS,
  SYS8_NORMALLED_ROUTES,
  SYS8_SUPRABLOCKS,
  SYS8_BLOCK_ROWS,
  buildSys8Blocks,
} from '@abdsynths/shared/components/synth-engines';
