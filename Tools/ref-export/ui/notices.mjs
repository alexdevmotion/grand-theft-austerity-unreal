// node Tools/ref-export/ui/notices.mjs
// Writes the notices behind the Credits page to Data/ui/notices, from the original's own files.
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { homedir } from 'node:os'
import { join, resolve } from 'node:path'

const reference = process.env.GTA_REFERENCE ?? join(homedir(), 'pers/toolchains/gta-reference')
const root = resolve(import.meta.dirname, '../../..')
const out = join(root, 'Data/ui/notices')
mkdirSync(out, { recursive: true })
const read = (path) => readFileSync(join(reference, 'public', path), 'utf8').trimEnd()
const write = (name, text) => writeFileSync(join(out, name + '.txt'), text.trimEnd() + '\n')

// The first section is the game's own licence. The npm packages after it are not in this version.
write('game', read('NOTICES.txt').split(/\n\n\nthree\n/)[0])
write('people', read('people/NOTICE.txt'))
const extracts = /58 extracts from Recorder Talks[\s\S]*?source and edits\./
const audio = read('audio/NOTICES.txt')
if (!extracts.test(audio)) throw Error('The paragraph on Recorder Talks has moved')
write('audio', audio.replace(extracts, 'The 58 extracts from Recorder Talks, Ce Ne Enervează, belong to the original\ngame. They are not included in this version.'))
const licence = (name) => readFileSync(join(root, 'Data/ui/fonts', `OFL-${name}.txt`), 'utf8').trim()
const [, terms] = licence('barlow').split(/(?=This Font Software is licensed)/)
write('interface', ['Typefaces', '', ...['barlow', 'courierprime', 'mansalva', 'inter'].map((name) => licence(name).split(/(?=This Font Software is licensed)/)[0].trim()), '', terms].join('\n'))
write('engine', `Grand Theft Austerity uses Unreal® Engine. Unreal® is a trademark or registered
trademark of Epic Games, Inc. in the United States of America and elsewhere.

Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.`)
