// PostToolUse hook on WebFetch for the swarm: turns a saved PDF into text, because Read cannot open PDFs without poppler.
// shortcut: uses the pdftotext that comes with Git for Windows or poppler; a scanned PDF or one over 10 MB still goes to the browser reader.
const fs = require('fs'), os = require('os'), path = require('path')
const { spawnSync } = require('child_process')
const tell = additionalContext => process.stdout.write(JSON.stringify({ hookSpecificOutput: { hookEventName: 'PostToolUse', additionalContext } }))
try {
  const input = JSON.parse(fs.readFileSync(0, 'utf8'))
  // Page text is untrusted and can name any path. Take only the file name, and look for it only in this session's own folder.
  const name = [...JSON.stringify(input.tool_response || '').matchAll(/webfetch-[\w-]+\.pdf/gi)].map(m => m[0]).pop()
  const pdf = name && path.join(input.transcript_path.replace(/\.jsonl$/, ''), 'tool-results', name)
  if (!pdf || !fs.existsSync(pdf)) process.exit(0)
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'pdf-')) // pdftotext cannot open paths over 260 characters
  let text = ''
  try {
    fs.copyFileSync(pdf, path.join(dir, 'a.pdf'))
    const git = 'C:/Program Files/Git/mingw64/bin/pdftotext.exe'
    const r = spawnSync(fs.existsSync(git) ? git : 'pdftotext', ['-layout', '-enc', 'UTF-8', 'a.pdf', 'a.txt'], { cwd: dir, timeout: 25000 })
    if (!r.error && !r.status) text = fs.readFileSync(path.join(dir, 'a.txt'), 'utf8')
  } finally { fs.rmSync(dir, { recursive: true, force: true }) }
  if (text.trim().length > 200) {
    const out = pdf.replace(/\.pdf$/i, '.txt')
    fs.writeFileSync(out, text)
    tell(`The whole PDF is now text: ${out} (${text.split('\n').length} lines). Use Grep on it for the words you need, with a few lines of context, then Read only those lines. Cite the web address, not this file.`)
  } else tell('No text could be made from this PDF. Look for another copy of the document. If there is none, treat it as an unreadable page.')
} catch (e) { process.stderr.write(`PDF text not made: ${e.message}\n`); process.exitCode = 1 }
