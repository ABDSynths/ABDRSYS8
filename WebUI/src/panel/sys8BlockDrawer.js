import { createBlockDrawer, registerUnitOverride } from '@abdsynths/shared/components/unit-kit';
import { t } from '../i18n/index.js';

export const SYS8_UNIT_ID = 'abdrsys8_standalone';

registerUnitOverride(SYS8_UNIT_ID, {
  expandMode: 'drawer',
  instanceLayout: 'split',
  knobTicks: 11,
});

export function createSys8BlockDrawer(bridge, getLocale = () => 'es', onParamChange = null) {
  return createBlockDrawer({
    id: 'sys8-block-drawer',
    unitId: SYS8_UNIT_ID,
    side: 'right',
    bridge,
    getLocale,
    t,
    onParamChange,
  });
}
