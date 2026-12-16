// Writes reference/<header>.md from the comments in include/kc.h and include/kc/*.h.
import { readFileSync, readdirSync, writeFileSync } from 'node:fs'
import { fileURLToPath, pathToFileURL } from 'node:url'

const include = fileURLToPath(new URL('../../include/', import.meta.url))
const out = fileURLToPath(new URL('../reference/', import.meta.url))

// the sidebar; every header has to be in a group
export const groups = [
  ['Core', ['kc']],
  ['Game state', ['flags', 'saves', 'progress', 'version']],
  ['Actors', ['actors', 'physics', 'anim', 'nodes', 'perception', 'combat', 'npcs', 'resources']],
  ['Player', ['player', 'abilities', 'items', 'equipment', 'input', 'camera']],
  ['World', ['world', 'nav', 'map', 'fx', 'sound']],
  ['Screens and story', ['ui', 'story', 'settings']],
  ['System', ['files', 'net', 'filters']],
]

const titles = { kc: 'Core', npcs: 'NPCs', fx: 'Effects', nav: 'Navigation', ui: 'Screens', anim: 'Animation' }
export const title = name => titles[name] ?? name[0].toUpperCase() + name.slice(1)
const source = name => (name === 'kc' ? 'include/kc.h' : `include/kc/${name}.h`)

function parse(text) {
  const items = []
  let comment = [], code = null, depth = 0
  const flushProse = () => {
    if (comment.length) items.push({ prose: comment.join(' ') })
    comment = []
  }
  const finish = () => {
    // a lowercase line after a full sentence starts the item's own note; anything before it introduces a section
    let split = 0
    for (let i = 1; i < comment.length; i++)
      if (/^[a-z]/.test(comment[i]) && /[.:]$/.test(comment[i - 1])) split = i
    if (split) items.push({ prose: comment.slice(0, split).join(' ') })
    const note = comment.slice(split).join(' ')
    const decl = code.join('\n').replace(/^KC_API /gm, '')
    const last = items[items.length - 1]
    if (!note && last?.decl && !last.closed) last.decl += '\n' + decl
    else items.push({ decl, note })
    comment = []
    code = null
  }
  for (const raw of text.split('\n')) {
    const line = raw.trimEnd()
    if (code) {
      code.push(line)
      depth += (line.match(/{/g) || []).length - (line.match(/}/g) || []).length
      if (depth === 0 && line.endsWith(';')) finish()
      continue
    }
    if (!line) {
      flushProse()
      const last = items[items.length - 1]
      if (last) last.closed = true
      continue
    }
    if (line.startsWith('//')) {
      comment.push(line.replace(/^\/\/ ?/, ''))
      continue
    }
    if (/^(#pragma|#include|#ifdef|#ifndef|#endif|extern "C"|}$)/.test(line) || /^#define KC_API\b/.test(line)) continue
    if (line.startsWith('#define')) {
      const [, def, note] = line.match(/^(#define\s+\S+\s+.*?)\s*(?:\/\/\s*(.*))?$/)
      if (note) comment.push(note)
      code = [def]
      finish()
      continue
    }
    if (/^(KC_API|typedef|enum|struct)\b/.test(line)) {
      code = [line]
      depth = (line.match(/{/g) || []).length - (line.match(/}/g) || []).length
      if (depth === 0 && line.endsWith(';')) finish()
    }
  }
  flushProse()
  return items
}

const names = decl => {
  const found = [...decl.matchAll(/\b(kc_\w+)\s*\((?!\*)|\(\*(kc_\w+)\)|}\s*(kc_\w+);|^typedef [^(]*?\b(kc_\w+);|^#define\s+(\w+)/gm)].map(
    m => m[1] ?? m[2] ?? m[3] ?? m[4] ?? m[5],
  )
  // enum constants get anchors too, after the typedef's name if there is one
  if (/^(typedef\s+)?enum\b/.test(decl)) found.push(...[...decl.matchAll(/\b(KC_[A-Z0-9_]+)\b/g)].map(m => m[1]))
  return [...new Set(found)]
}

// an enum's heading: its typedef name, the constants' shared prefix, or the constants themselves
function heading(decl, ids) {
  if (decl.startsWith('typedef')) return ids[0]
  if (!decl.startsWith('enum') || ids.length < 2) return ids.join(', ')
  let prefix = ids[0]
  for (const id of ids) while (!id.startsWith(prefix)) prefix = prefix.slice(0, -1)
  prefix = prefix.slice(0, prefix.lastIndexOf('_') + 1)
  return prefix.length > 3 ? prefix + '\\*' : ids.join(', ')
}

function render(name, items, where) {
  // identifiers become code, and links where they are documented
  const words = s =>
    s
      .replace(/[<>{}*]/g, c => ({ '<': '&lt;', '>': '&gt;', '{': '&#123;', '}': '&#125;', '*': '\\*' })[c])
      .replace(/\b((?:kc|KC)_\w+)\b/g, id => {
        const at = where.get(id)
        if (!at) return '`' + id + '`'
        return at.page === name ? `[\`${id}\`](#${at.anchor})` : `[\`${id}\`](./${at.page}#${at.anchor})`
      })
  // header comments are lowercase fragments; a leading parameter ("order: ...") stays as code
  const sentence = s => {
    const param = s.match(/^(\w+):\s/)
    let t = param ? '`' + param[1] + '`' + s.slice(param[1].length) : /^[a-z]+\b(?![_(])/.test(s) ? s[0].toUpperCase() + s.slice(1) : s
    return /[.!?)]$/.test(t) ? t : t + '.'
  }
  const lines = [
    '---',
    `title: ${title(name)}`,
    `source: ${source(name)}`,
    '---',
    '',
    `# ${title(name)}`,
    '',
    `Declared in \`${source(name)}\`. Include \`<kc.h>\`, which brings in every header.`,
    '',
  ]
  for (const item of items) {
    if (item.prose) {
      // a rule keeps a section's opening words from reading as the end of the item above
      if (lines.at(-2)?.startsWith('```')) lines.push('---', '')
      lines.push(words(sentence(item.prose)), '')
      continue
    }
    const ids = names(item.decl)
    if (ids.length) {
      lines.push(`### ${heading(item.decl, ids)} {#${ids[0]}}`, '')
      const extra = ids.slice(1).map(id => `<span id="${id}"></span>`).join('')
      if (extra) lines.push(extra, '')
    }
    if (item.note) lines.push(words(sentence(item.note)), '')
    lines.push('```c', item.decl, '```', '')
  }
  return lines.join('\n')
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const headers = ['kc', ...readdirSync(include + 'kc').filter(f => f.endsWith('.h')).map(f => f.slice(0, -2))]
  const listed = groups.flatMap(([, h]) => h)
  const missing = headers.filter(h => !listed.includes(h))
  if (missing.length) throw new Error(`not in any sidebar group: ${missing.join(', ')}`)
  const parsed = new Map(headers.map(h => [h, parse(readFileSync(include + (h === 'kc' ? 'kc.h' : `kc/${h}.h`), 'utf8'))]))
  const where = new Map()
  for (const [h, items] of parsed)
    for (const item of items) if (item.decl) for (const id of names(item.decl)) where.set(id, { page: h, anchor: id })
  for (const [h, items] of parsed) writeFileSync(`${out}${h}.md`, render(h, items, where))
  console.log(`reference: ${headers.length} headers, ${where.size} names`)
}
