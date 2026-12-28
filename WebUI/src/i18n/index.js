import { createSynthI18n, DEFAULT_STORAGE_KEY } from '@abdsynths/shared/i18n';
import { EN_LOCALE } from './locales/en.js';
import { ES_LOCALE } from './locales/es.js';

const i18n = createSynthI18n({
  locales: {
    en: EN_LOCALE,
    es: ES_LOCALE,
  },
  storageKey: DEFAULT_STORAGE_KEY,
  defaultLocale: 'es',
});

export const { t, getLocale, setLocale, onLocaleChange } = i18n;
export const initI18n = (loc) => setLocale(loc === 'en' ? 'en' : 'es');
export { EN_LOCALE, ES_LOCALE };
export default i18n;
