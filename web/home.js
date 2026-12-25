import { $ } from './analyzer/dom.js';
import { startLanguage, setLanguage, lang } from './analyzer/i18n.js';
const TEXT = {
  es: {
    editor: 'Editor de pantallas', editorText: 'Diseña las páginas y listas de Live y llévalas al coche en el USB.', editorImage: 'Una página hecha con el editor: dos relojes, valores y luces de cambio',
    analyzer: 'Analizador de CSV', analyzerText: 'Abre los registros de Live: gráficas, mapa, aceleraciones e informe. Los archivos no salen de tu navegador.',
    repo: 'Código, descargas y ayuda en GitHub', language: 'English',
  },
  en: {
    editor: 'Screen editor', editorText: 'Design the pages and lists of Live and take them to the car on the USB drive.', editorImage: 'A page made with the editor: two dials, values and shift lights',
    analyzer: 'CSV analyzer', analyzerText: 'Open the logs of Live: charts, map, acceleration and report. The files never leave your browser.',
    repo: 'Code, downloads and help on GitHub', language: 'Español',
  },
};
function render() {
  for (const e of document.querySelectorAll('[data-i18n]')) e.textContent = TEXT[lang][e.dataset.i18n];
  for (const e of document.querySelectorAll('[data-i18n-alt]')) e.alt = TEXT[lang][e.dataset.i18nAlt];
  $('language').textContent = TEXT[lang].language;
  document.documentElement.lang = lang;
}
$('language').onclick = () => { setLanguage(lang === 'es' ? 'en' : 'es'); render(); };
startLanguage(); render();
