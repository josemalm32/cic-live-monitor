// The screens file on the USB drive: written straight to it where the browser can, or as a ZIP to extract there.
import { zip } from './zip.js';
import { el } from '../analyzer/dom.js';

const FOLDERS = ['CFW_DATA', 'n57-monitor'], NAME = 'screens.txt';
export const canWrite = () => 'showDirectoryPicker' in window;

/** Asks for the drive and writes the file. false = the user closed the question. */
export async function writeUsb(text) {
  let folder;
  try { folder = await window.showDirectoryPicker({ id: 'cic-usb', mode: 'readwrite' }); } catch (e) {
    if (e.name === 'AbortError') return false;
    throw e;
  }
  // Who picks one of the folders inside the drive means the same file.
  for (const name of FOLDERS.slice(FOLDERS.indexOf(folder.name) + 1)) folder = await folder.getDirectoryHandle(name, { create: true });
  const file = await (await folder.getFileHandle(NAME, { create: true })).createWritable();
  await file.write(text); await file.close();
  return true;
}
export function downloadZip(text) {
  const bytes = zip([...FOLDERS, NAME].join('/'), new TextEncoder().encode(text));
  const a = el('a', { href: URL.createObjectURL(new Blob([bytes], { type: 'application/zip' })), download: 'live-screens.zip' });
  a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}
