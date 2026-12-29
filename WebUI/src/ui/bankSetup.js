import '@abdsynths/shared/components/BankManager/unifiedBank.css';
import {
  createWorkspacePropertiesSaver, ensureWorkspaceGate, openWorkspaceBackupModal, UnifiedBankModal,
} from '@abdsynths/shared/components/BankManager/index.js';
import { createWorkspaceStorageDriver } from '@abdsynths/shared/utils/BanksStorage/index.js';
import {
  applyWorkspaceBackup, createWorkspaceBackup, encodeCoverToWebpDataUrl,
  inspectBackupRestorePlan, scanWorkspace, storeCoverDataUrl,
} from '@abdsynths/bank-manager-workspace';
import { parseS8pBank } from './s8pParser.js';
import { t } from '../i18n/index.js';

const SCOPE_MODELS = ['abdrsys8', 'roland_system8', 'roland-system8'];
const MODEL_CATALOG = [{ modelId: 'abdrsys8', brand: 'Roland', name: 'SYSTEM-8' }];
const BUILTIN_REL = 'builtin:abdrsys8-factory';
const IMPORTED_REL = 'imported:abdrsys8-s8p';

export function openSys8UnifiedBankModal({ bridge, locale = 'es', openBackupOnMount = false, onClose } = {}) {
  const storageDriver = createWorkspaceStorageDriver({});
  let modal = null;
  let lastWsBanks = [];
  let factoryPresets = [];
  let currentBankRelPath = BUILTIN_REL;

  const setStatus = (msg) => { modal?.setStatus?.(msg); };
  const buildBuiltIns = () => {
    const banks = [{
      relPath: BUILTIN_REL,
      name: t('modals.builtinBankName'),
      modelId: 'abdrsys8',
      isBuiltIn: true,
      presetCount: factoryPresets.length || 16,
    }];
    const imported = bridge?.getImportedBank?.();
    if (imported?.patches?.length) {
      banks.push({
        relPath: IMPORTED_REL,
        name: `${t('modals.importedS8pBank')}: ${imported.bankName}`,
        modelId: 'abdrsys8',
        isBuiltIn: true,
        presetCount: imported.patches.length,
      });
    }
    return banks;
  };

  const openBackupModal = () => openWorkspaceBackupModal({
    banks: lastWsBanks, scopeModels: SCOPE_MODELS, models: MODEL_CATALOG, locale,
    onCreateBackup: ({ selectedModels }) => createWorkspaceBackup({ driver: storageDriver, scopeModels: SCOPE_MODELS, selectedModels }),
    onInspectBackupPlan: (backupBytes) => inspectBackupRestorePlan({ driver: storageDriver, backupBytes, scopeModels: SCOPE_MODELS }),
    onApplyBackup: ({ backupBytes, selectedRelPaths, conflictStrategy }) => applyWorkspaceBackup({ driver: storageDriver, backupBytes, selectedRelPaths, conflictStrategy, scopeModels: SCOPE_MODELS }),
    onRestored: () => refreshWorkspace(),
  });

  const refreshWorkspace = async () => {
    let cfg = await storageDriver.getConfig?.().catch(() => null);
    if (cfg?.configured !== true || !cfg?.banksRootDir || cfg?.exists === false) {
      const gate = await ensureWorkspaceGate({ storageDriver, locale, synthName: 'ABDRSYS8' });
      if (gate?.configured !== true) return;
      cfg = gate;
      await bridge?.rpc?.('bootstrapWorkspace', {}).catch(() => {});
    }
    const root = String(cfg?.banksRootDir || '').replace(/\\/g, '/').replace(/\/+$/, '');
    if (root) setStatus(`${t('modals.workspacePrefix')}: ${root}`);
    if (typeof bridge?.refreshNativePresets === 'function') {
      const list = await bridge.refreshNativePresets().catch(() => []);
      if (Array.isArray(list) && list.length) factoryPresets = list;
    }
    const res = await scanWorkspace({ driver: storageDriver, scopeModels: SCOPE_MODELS, modelCatalog: MODEL_CATALOG }).catch(() => ({ banks: [] }));
    lastWsBanks = Array.isArray(res?.banks) ? res.banks : [];
    modal?.setWorkspaceData?.({ banks: lastWsBanks, builtInBanks: buildBuiltIns() });
  };

  modal = new UnifiedBankModal({
    modelId: 'abdrsys8',
    locale,
    badge: 'SYS-8',
    title: t('modals.bankTitle'),
    size: 'xl',
    mode: 'modal',
    closedby: 'any',
    closeLabel: t('modals.close'),
    scopeModels: SCOPE_MODELS,
    modelCatalog: MODEL_CATALOG,
    builtInBanks: buildBuiltIns(),
    banks: [],
    onRefresh: refreshWorkspace,
    ...createWorkspacePropertiesSaver({
      storageDriver, defaultModelId: 'abdrsys8', encodeCover: encodeCoverToWebpDataUrl,
      storeCoverDataUrl, onSaved: refreshWorkspace,
    }),
    getBankPresets: async (bank) => {
      currentBankRelPath = bank?.relPath || BUILTIN_REL;
      if (currentBankRelPath === IMPORTED_REL) {
        const imported = bridge?.getImportedBank?.();
        return (imported?.patches || []).map((p, i) => ({
          index: Number(p.index ?? i), name: p.name, categoryId: 0, params: p.state,
        }));
      }
      if (!bank || bank.isBuiltIn || currentBankRelPath === BUILTIN_REL) {
        if (!factoryPresets.length && typeof bridge?.refreshNativePresets === 'function') {
          const list = await bridge.refreshNativePresets().catch(() => []);
          if (Array.isArray(list) && list.length) factoryPresets = list;
        }
        return factoryPresets.map((p, i) => ({
          index: Number(p?.index ?? i), name: p?.name || `Preset ${i + 1}`, categoryId: p?.category ?? 0,
        }));
      }
      const raw = await storageDriver.readFile?.(bank.relPath, 'base64').catch(() => null);
      if (raw) {
        const bytes = typeof raw === 'string' ? Uint8Array.from(atob(raw), (c) => c.charCodeAt(0)) : new Uint8Array(raw);
        const parsed = parseS8pBank(bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength));
        if (parsed.ok) return parsed.patches.map((p, i) => ({ index: i, name: p.name, categoryId: 0, params: p.state }));
      }
      setStatus(t('modals.bankLoadError'));
      return [];
    },
    onLoadSlot: async (slot, slotIdx) => {
      if (!slot) return false;
      if (slot.params) return bridge?.applyBankPreset?.({ name: slot.name, params: slot.params });
      if (currentBankRelPath === BUILTIN_REL) {
        const idx = Number.isFinite(Number(slot?.index)) ? Number(slot.index) : slotIdx;
        await bridge?.loadFactoryPreset?.(idx);
        return true;
      }
      return false;
    },
    onOpenBackup: openBackupModal,
    onClose: () => { onClose?.(); },
  });

  modal.open();
  void refreshWorkspace().then(() => { if (openBackupOnMount) openBackupModal(); });
  return { modal, close: () => modal.close() };
}
