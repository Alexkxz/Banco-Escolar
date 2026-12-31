/** ZIP sin compresión: lo justo para entregar varios archivos con sus carpetas. */
const table = Array.from({ length: 256 }, (_, n) => {
  let c = n
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1
  return c >>> 0
})
export const crc32 = (bytes: Uint8Array) => (bytes.reduce((c, byte) => table[(c ^ byte) & 255] ^ (c >>> 8), 0xffffffff) ^ 0xffffffff) >>> 0

export function zip(files: Record<string, Uint8Array>): Blob {
  const parts: Uint8Array[] = []
  const central: Uint8Array[] = []
  let offset = 0
  const header = (size: number, fields: [number, number, number][]) => {
    const view = new DataView(new ArrayBuffer(size))
    for (const [at, length, value] of fields) length === 4 ? view.setUint32(at, value, true) : view.setUint16(at, value, true)
    return new Uint8Array(view.buffer)
  }
  for (const [path, content] of Object.entries(files)) {
    const name = new TextEncoder().encode(path)
    const crc = crc32(content)
    // Fecha fija válida (1 de enero de 2026).
    const date = ((2026 - 1980) << 9) | (1 << 5) | 1
    parts.push(header(30, [[0, 4, 0x04034b50], [4, 2, 20], [12, 2, date], [14, 4, crc], [18, 4, content.length], [22, 4, content.length], [26, 2, name.length]]), name, content)
    central.push(header(46, [[0, 4, 0x02014b50], [4, 2, 20], [6, 2, 20], [14, 2, date], [16, 4, crc], [20, 4, content.length], [24, 4, content.length], [28, 2, name.length], [42, 4, offset]]), name)
    offset += 30 + name.length + content.length
  }
  const size = central.reduce((sum, part) => sum + part.length, 0)
  const count = Object.keys(files).length
  const end = header(22, [[0, 4, 0x06054b50], [8, 2, count], [10, 2, count], [12, 4, size], [16, 4, offset]])
  return new Blob([...parts, ...central, end] as BlobPart[], { type: 'application/zip' })
}
