// A ZIP with one stored file: what the USB drive needs, folders included.
function crc32(bytes) {
  let c = ~0;
  for (const b of bytes) {
    c ^= b;
    for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (c & 1 ? 0xedb88320 : 0);
  }
  return ~c >>> 0;
}
export function zip(name, bytes) {
  const path = new TextEncoder().encode(name), crc = crc32(bytes), n = bytes.length;
  // version, flags (UTF-8), method, time, date (1 January 1980), CRC, sizes, length of the name, extra
  const common = [20, 0, 0, 8, 0, 0, 0, 0, 33, 0, ...u32(crc), ...u32(n), ...u32(n), ...u16(path.length), 0, 0];
  const local = [0x50, 0x4b, 3, 4, ...common, ...path];
  const central = [0x50, 0x4b, 1, 2, 20, 0, ...common, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, ...u32(0), ...path];
  const end = [0x50, 0x4b, 5, 6, 0, 0, 0, 0, 1, 0, 1, 0, ...u32(central.length), ...u32(local.length + n), 0, 0];
  return new Uint8Array([...local, ...bytes, ...central, ...end]);
}
const u16 = (v) => [v & 255, v >>> 8 & 255];
const u32 = (v) => [...u16(v), ...u16(v >>> 16)];
