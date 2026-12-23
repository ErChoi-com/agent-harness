// Run: node swarm-research.test.js   Checks the replace, stop and audit rules with fake agents, and the context cap with a fake transcript.
const assert = require('assert'), fs = require('fs'), os = require('os'), path = require('path')
const { spawnSync } = require('child_process')
const src = fs.readFileSync(path.join(__dirname, '../../workflows/swarm-research.js'), 'utf8').replace('export const meta', 'const meta')
const AsyncFunction = (async () => {}).constructor
const run = (args, agent) => new AsyncFunction('args', 'agent', 'parallel', 'log', src)(args, agent, ts => Promise.all(ts.map(t => t().catch(() => null))), () => {})
const base = { question: 'q', date: 'd', researchers: 1, maxShifts: 4, parts: ['price', 'shipping', 'tax'], slices: [{ id: 's1', question: 'a' }], worker: 'low', auditor: 'high' }
const find = (texts, o = {}) => ({ claims: texts.map(claim => ({ claim, source: 'u' })), missing: ['price'], not_stated: [], open_leads: ['x'], angles_tried: [], needs_browser: [], hit_context_cap: false, ...o })
const okAudit = { problems: [], checked: ['s1.1'], report: 'the answer' }
const sent = p => JSON.parse(p.match(/\nDATA: (.*)/)[1]) // what the auditor gets
const fake = (shifts, audits = [okAudit]) => { const calls = []; return { calls, agent: async (p, o) => { calls.push({ p, ...o }); return o.label === 'auditor' ? audits.shift() : shifts.shift() } } }

;(async () => {
  let f = fake([find(['red fox', 'blue sky'], { hit_context_cap: true }), find(['green sea', 'gold sun'], { missing: [] })])
  let r = await run(base, f.agent)
  assert.deepEqual(r.slices[0].shifts.map(s => s.reason), ['context full', 'answered'])
  assert(f.calls[1].p.includes('STILL MISSING: ["price"]') && f.calls[1].p.includes('red fox') && f.calls[2].model === 'high' && f.calls[0].model === 'low')
  assert.deepEqual(sent(f.calls.at(-1).p)[0].claims.map(c => c.id), ['s1.1', 's1.2', 's1.3', 's1.4'])

  f = fake([find(['red fox', 'blue sky']), find(['red fox']), null, find(['never', 'runs'])])
  r = await run(base, f.agent)
  assert.deepEqual(r.slices[0].shifts.map(s => s.reason), ['shift over', 'diminishing returns', 'died'])
  assert(f.calls[2].p.includes('clearly different angle'))

  // One audit, last. Its report comes back without the raw claims. A dead auditor means not audited, and then the claims come back.
  const done = () => find(['red fox', 'blue sky'], { missing: [], needs_browser: ['u/quote: 5 boards'] })
  f = fake([done(), done()], [okAudit])
  r = await run({ ...base, researchers: 2, slices: [...base.slices, { id: 's2', question: 'b' }] }, f.agent)
  assert.deepEqual(f.calls.map(c => c.label), ['s1 worker 1', 's2 worker 1', 'auditor'])
  assert(f.calls[2].p.includes('LIMIT: 22 tool calls') && f.calls[2].p.includes('Keep 2 of them')) // one lookup per slice for weak claims
  assert(r.audited && r.report === 'the answer' && !r.slices[0].claims && r.slices[0].browser[0] === 'u/quote: 5 boards')
  const got1 = sent(f.calls.at(-1).p)[0]
  assert(got1.browser.length && got1.ended === 'answered' && got1.leads)
  for (const dead of [() => null, () => { throw new Error('x') }, () => ({ ...okAudit, report: '' })]) {
    r = await run(base, async (p, o) => o.label === 'auditor' ? dead() : done())
    assert(r.audited === false && !r.report && r.slices[0].claims.length === 2 && r.slices[0].leads)
  }

  f = fake([find(['sales rose in 2024', 'blue sky']), find(['Sales rose in 2024.', 'blue sky.']), find([])])
  r = await run(base, f.agent)
  assert.equal(r.slices[0].shifts[1].reason, 'diminishing returns')
  await assert.rejects(run({ ...base, auditor: 'low' }, f.agent))
  await assert.rejects(run({ ...base, researchers: 5 }, f.agent), /5 researchers need 5 slices, got 1/)
  const hook = fs.readFileSync(path.join(__dirname, '../../agents/swarm-worker.md'), 'utf8').match(/node "(.+?)"/)[1].replace(/^.*?\/\.claude/, path.join(__dirname, '../..'))
  assert(fs.existsSync(hook), `the worker's context hook is missing: ${hook}`)
  // The first gap starts one browser reader. A full or dead one hands its gaps to a fresh one. No gap, no reader.
  const deskRun = async (gapsBySlice, readings, o = {}) => {
    const calls = [], ids = Object.keys(gapsBySlice); let live = 0, most = 0
    const agent = async (p, c) => {
      calls.push({ p, ...c })
      if (c.label === 'auditor') return okAudit
      if (!c.label.startsWith('browser')) return find([`fox ${c.label}`, `sky ${c.label}`], { missing: [], needs_browser: gapsBySlice[c.label.split(' ')[0]] })
      most = Math.max(most, ++live); await new Promise(r => setTimeout(r, 5)); live--
      const x = readings.shift(); if (x === 'throw') throw new Error('x'); return x
    }
    const r = await run({ ...base, browser: 'mid', researchers: ids.length, slices: ids.map(id => ({ id, question: id })), ...o }, agent)
    return { r, most, readers: calls.filter(c => c.label.startsWith('browser')), audit: calls.at(-1) }
  }
  const got = (number, claim) => ({ number, status: 'read', claims: [{ claim, source: 'u' }] })
  let d = await deskRun({ s1: [], s2: [] }, [])
  assert.equal(d.readers.length, 0)
  d = await deskRun({ s1: ['p1', 'p2'], s2: ['p3'] }, [{ gaps: [got(1, '$5'), { number: 2, status: 'not reached', claims: [] }], tips: ['wait 8 s'] }, { gaps: [got(1, '$6'), { number: 2, status: 'unreadable', reason: 'froze', claims: [] }], tips: [] }])
  assert.equal(d.most, 1)
  assert(d.readers[0].p.includes('10 tool calls for each gap'))
  assert(d.readers.length === 2 && d.readers[0].model === 'mid' && d.readers[1].p.includes('wait 8 s'))
  assert(d.audit.label === 'auditor' && d.audit.p.includes('$5') && d.audit.p.includes('read_in_browser'))
  const all = sent(d.audit.p).flatMap(s => s.claims.filter(c => c.read_in_browser).map(c => c.claim)).sort()
  assert.deepEqual(all, ['$5', '$6'])
  assert.deepEqual(d.r.slices.flatMap(s => s.browser).map(b => b.includes('froze')), [true])
  // Slow readers and gaps that trickle in lose nothing, the oldest gap goes first, and an unreadable gap keeps its claims.
  const pages = Array.from({ length: 24 }, (_, i) => `p${i}`), order = []
  const one = p => { const gaps = JSON.parse(p.match(/GAPS: (.*)/)[1]); order.push(gaps[0].look_up); return { gaps: gaps.map((g, i) => i ? { number: g.number, status: 'not reached', claims: [] } : got(1, g.look_up)), tips: [] } }
  let s = await run({ ...base, browser: 'mid' }, async (p, c) => c.label === 'auditor' ? okAudit : c.label.startsWith('browser') ? one(p) : find(['fox', 'sky'], { missing: [], needs_browser: pages }))
  assert.deepEqual([order, s.slices[0].browser, s.readers.length], [pages, [], 24])
  d = await deskRun({ s1: ['p1'] }, [{ gaps: [{ number: 1, status: 'unreadable', reason: 'login', claims: [{ claim: 'ships by UPS', source: 'u' }] }], tips: [] }])
  assert(d.r.slices[0].browser[0] === 'p1 (login)' && sent(d.audit.p)[0].claims.at(-1).claim === 'ships by UPS')
  // A gap at any moment around a reader's end still gets a reader.
  for (let wait = 0; wait < 20; wait++) {
    const late = async (p, c) => {
      if (c.label === 'auditor') return okAudit
      if (c.label.startsWith('browser')) return one(p)
      if (c.label.startsWith('s2')) for (let i = 0; i < wait; i++) await null
      return find([`fox ${c.label}`, `sky ${c.label}`], { missing: [], needs_browser: [c.label] })
    }
    s = await run({ ...base, browser: 'mid', researchers: 2, slices: [{ id: 's1', question: 'a' }, { id: 's2', question: 'b' }] }, late)
    assert.deepEqual(s.slices.flatMap(x => x.browser), [], `gap lost at timing ${wait}`)
  }
  d = await deskRun({ s1: ['p1'] }, ['throw', null])
  assert(d.readers.length === 2 && d.r.slices[0].browser[0] === 'p1 (not reached)' && d.r.audited)
  assert.deepEqual(d.r.readers.map(x => x.died), ['x', 'no result'])
  d = await deskRun({ s1: ['p1'] }, [], { browser: undefined })
  assert(d.readers.length === 0 && d.r.slices[0].browser[0] === 'p1')

  // A page is not visited again for a later worker, and that request stays on record. Two questions from one worker both go.
  const first = ['https://a.com/q?id=1: 5 boards', 'https://a.com/q?id=1: shipping', 'https://a.com/#/B: x'], second = ['https://a.com/q?id=1/ - 100 boards', 'https://a.com/#/b: x', 'https://b.com']
  let shift = 0, heard; const read = []
  s = await run({ ...base, browser: 'mid', maxShifts: 2 }, async (p, c) => {
    if (c.label === 'auditor') { heard = sent(p)[0].browser; return okAudit }
    if (c.label.startsWith('browser')) { const g = JSON.parse(p.match(/GAPS: (.*)/)[1]); read.push(...g.map(x => x.look_up)); return { gaps: g.map((x, i) => got(i + 1, `$${i}`)), tips: [] } }
    if (shift) assert(p.includes('5 boards | https://a.com/q?id=1: shipping'))
    return find([`fox ${shift}`, `sky ${shift}`], { needs_browser: [first, second][shift++] })
  })
  assert.deepEqual(read, [...first, ...second.slice(1)])
  assert(heard.length === 1 && heard[0].includes('100 boards'))

  // Leads alone start no second worker. A missing part does, also after the context cap or a death, and it reaches the auditor and the result.
  const parts = async (...shifts) => { f = fake(shifts); r = await run({ ...base, maxShifts: 2 }, f.agent); return { n: f.calls.length - 1, seen: sent(f.calls.at(-1).p)[0].missing, out: r.slices[0].missing, second: f.calls[1].p } }
  assert.equal((await parts(find(['a', 'b'], { missing: [], open_leads: ['date of the price?'] }))).n, 1)
  // Workers can only name the parts we asked for. A slice can have its own parts, and no parts at all is an error.
  const enumOf = c => c.schema.properties.missing.items.enum
  assert.deepEqual(enumOf(f.calls[0]), base.parts)
  f = fake([find(['a', 'b'], { missing: [] })]); await run({ ...base, slices: [{ id: 's1', question: 'a', parts: ['rate'] }] }, f.agent)
  assert(enumOf(f.calls[0])[0] === 'rate' && f.calls[0].p.includes('PARTS TO ANSWER: ["rate"]'))
  await assert.rejects(run({ ...base, parts: undefined }, f.agent), /needs parts/)
  await assert.rejects(run({ ...base, parts: 'price' }, f.agent), /needs parts/)
  // A part the official pages do not state starts no second worker, but the auditor and the result name it. Missing wins over not stated.
  assert.equal((await parts(find(['a', 'b'], { missing: [], not_stated: ['tax'] }))).n, 1)
  assert.deepEqual([sent(f.calls.at(-1).p)[0].not_stated, r.slices[0].not_stated], [['tax'], ['tax']])
  await parts(find(['a', 'b'], { missing: ['price'], not_stated: ['tax'] }), find(['c', 'd'], { missing: ['tax'] }))
  assert.deepEqual([r.slices[0].missing, r.slices[0].not_stated], [['tax'], []])
  // A worker that calls every part "not stated" gets a second one with all parts.
  const blank = await parts(find(['founded 1999'], { missing: [], not_stated: base.parts }), find(['c', 'd'], { missing: [], not_stated: base.parts }))
  assert(blank.n === 2 && blank.second.includes('STILL MISSING: ["price","shipping","tax"]') && r.slices[0].not_stated.length === 3 && !blank.out.length)
  // The auditor sees the parts and the leads of every worker. A worker that throws costs its own findings only.
  await parts(find(['a', 'b'], { open_leads: ['setup fee?'] }), find(['c', 'd'], { missing: [], open_leads: [] }))
  assert.deepEqual([sent(f.calls.at(-1).p)[0].parts, sent(f.calls.at(-1).p)[0].leads], [base.parts, ['setup fee?']])
  const own = { ...base, maxShifts: 2, parts: undefined, slices: [{ id: 's1', question: 'a', parts: ['rate'] }, { id: 's2', question: 'b', parts: ['fee'] }], researchers: 2 }
  const seen = []
  await run(own, async (p, o) => {
    if (o.label === 'auditor') { seen.push(...sent(p)); return okAudit }
    if (o.label === 's1 worker 2') throw new Error('x')
    if (o.label === 's2 worker 1') return null
    if (o.label === 's2 worker 2') { assert(p.includes('STILL MISSING: ["fee"]')); return null }
    return find(['a', 'b'], { missing: ['rate'] })
  })
  assert.deepEqual(seen.map(s => [s.claims.length, s.missing]), [[2, ['rate']], [0, ['fee']]])
  assert((await parts(find(['a'], { missing: ['tax'] }), find(['c', 'd'], { missing: [] }))).second.includes('return every one of these'))
  let q = await parts(find(['a', 'b'], { missing: ['shipping'], hit_context_cap: true }), find(['c', 'd'], { missing: ['shipping'] }))
  assert.deepEqual([q.n, q.seen, q.out], [2, ['shipping'], ['shipping']])
  q = await parts(null, find(['a', 'b'], { missing: [] }))
  assert(q.n === 2 && q.second.includes('STILL MISSING: ["price","shipping","tax"]') && !q.out.length)
  // A page that gave only part of what was asked keeps its claims and stays on record.
  d = await deskRun({ s1: ['p1: price and shipping'] }, [{ gaps: [{ number: 1, status: 'unreadable', reason: 'no shipping shown', claims: [{ claim: '$5', source: 'u' }] }], tips: [] }])
  assert(sent(d.audit.p)[0].browser[0].includes('no shipping shown') && sent(d.audit.p)[0].claims.at(-1).claim === '$5')

  // The default is two workers per slice.
  f = fake([find(['red fox', 'blue sky']), find(['green sea', 'gold sun']), find(['never', 'runs'])])
  r = await run({ ...base, maxShifts: undefined }, f.agent)
  assert.equal(r.slices[0].shifts.length, 2)
  f = fake([null, null])
  await assert.rejects(run(base, f.agent), /nothing to audit/)
  assert(!f.calls.some(c => c.label === 'auditor'))

  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'swarm-'))
  const sub = path.join(dir, 'sess', 'subagents', 'workflows', 'wf')
  fs.mkdirSync(sub, { recursive: true })
  const cap = tokens => {
    fs.writeFileSync(path.join(sub, 'agent-a1.jsonl'), JSON.stringify({ message: { usage: { input_tokens: 1, cache_read_input_tokens: tokens } } }) + '\n')
    return spawnSync(process.execPath, [path.join(__dirname, 'context-cap.js')], { input: JSON.stringify({ agent_id: 'a1', transcript_path: path.join(dir, 'sess.jsonl') }), encoding: 'utf8', env: { ...process.env, SWARM_CONTEXT_CAP: '1000' } })
  }
  assert.equal(cap(500).stdout, '')
  assert.equal(JSON.parse(cap(5000).stdout).hookSpecificOutput.permissionDecision, 'deny')
  // A saved PDF gets a text copy next to it. The page can name any path, but only a file in this session's own folder is touched.
  const line = (_, i) => `BT /F1 10 Tf 20 ${700 - i * 20} Td (Deep-sleep current is ${i} uA) Tj ET`, body = Array.from({ length: 12 }, line).join('\n')
  const good = `%PDF-1.4\n1 0 obj<</Type/Catalog/Pages 2 0 R>>endobj\n2 0 obj<</Type/Pages/Kids[3 0 R]/Count 1>>endobj\n3 0 obj<</Type/Page/Parent 2 0 R/MediaBox[0 0 600 800]/Contents 4 0 R/Resources<</Font<</F1 5 0 R>>>>>>endobj\n4 0 obj<</Length ${body.length}>>stream\n${body}\nendstream endobj\n5 0 obj<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>endobj\ntrailer<</Root 1 0 R>>\n`
  const mine = path.join(dir, 'sess', 'tool-results'), other = path.join(dir, 'other', 'tool-results')
  for (const [d, n, data] of [[mine, 'webfetch-1-a', good], [mine, 'webfetch-2-b', 'broken'], [other, 'webfetch-3-c', good]]) { fs.mkdirSync(d, { recursive: true }); fs.writeFileSync(path.join(d, `${n}.pdf`), data) }
  const hookSays = file => spawnSync(process.execPath, [path.join(__dirname, 'pdf-text.js')], { input: JSON.stringify({ transcript_path: path.join(dir, 'sess.jsonl'), tool_response: { result: `page\n\n[Binary content (application/pdf, 1KB) also saved to ${file}]` } }), encoding: 'utf8' }).stdout
  assert.match(hookSays(path.join(mine, 'webfetch-1-a.pdf')), /webfetch-1-a\.txt/)
  assert(fs.readFileSync(path.join(mine, 'webfetch-1-a.txt'), 'utf8').includes('Deep-sleep current is 7 uA'))
  assert.match(hookSays(path.join(mine, 'webfetch-2-b.pdf')), /No text could be made/)
  const t0 = Date.now()
  for (const bad of [path.join(other, 'webfetch-3-c.pdf'), '\\\\192.0.2.1\\s\\tool-results\\webfetch-4-d.pdf', path.join(mine, '..', '..', 'x.pdf')]) assert.equal(hookSays(bad), '')
  assert(Date.now() - t0 < 5000 && !fs.existsSync(path.join(other, 'webfetch-3-c.txt')))
  fs.rmSync(dir, { recursive: true })
  console.log('ok')
})().catch(e => { console.error(e); process.exit(1) })
