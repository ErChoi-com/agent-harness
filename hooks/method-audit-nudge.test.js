// Run: node method-audit-nudge.test.js
const assert = require('assert'), fs = require('fs'), os = require('os'), path = require('path');
const { spawnSync } = require('child_process');
const user = t => ({ type: 'user', message: { content: t } });
const result = { type: 'user', message: { content: [{ type: 'tool_result', content: 'x' }] } };
const use = (name, input = {}) => ({ type: 'assistant', message: { content: [{ type: 'tool_use', name, input }] } });
const work = [user('a'), use('Edit'), result, use('Write'), result];
const f = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'nudge-')), 't.jsonl');
const run = rows => {
  fs.writeFileSync(f, rows.map(r => JSON.stringify(r)).join('\n'));
  return spawnSync(process.execPath, [path.join(__dirname, 'method-audit-nudge.js')], { input: JSON.stringify({ transcript_path: f }), encoding: 'utf8', env: { ...process.env, AUDIT_EVERY: '' } }).stdout;
};
const x = (n, rows) => Array(n).fill(rows).flat();
const chat = [user('q'), use('Read'), result];
assert.equal(run(x(5, work)), '');
assert(run(x(6, work)).includes('[AUDIT DUE] 6 turns'));
assert.equal(run(x(9, chat)), '');
assert.equal(run([...x(6, work), user('b'), use('Agent', { subagent_type: 'auditor' }), ...x(2, work)]), '');
assert(run([...x(6, work), user('b'), use('Agent', { subagent_type: 'method-auditor' })]).includes('[AUDIT DUE]'));
assert.equal(run(x(9, [user('a'), use('Agent', { subagent_type: 'auditor' })])), '');

// A method check must see all work since the previous check, including work later in the turn that started it.
const check = use('Agent', { subagent_type: 'method-auditor' });
const edit = n => use('Edit', { file_path: 'work' + n });
const notice = user('<task-notification>x</task-notification>');
const show = (rows, page = '1') => { fs.writeFileSync(f, rows.map(r => JSON.stringify(r)).join('\n')); return spawnSync(process.execPath, [path.join(__dirname, 'recent-turns.js'), f, page], { encoding: 'utf8' }).stdout; };
const session = [user('a'), edit(0), check, edit(1), ...[2, 3, 4].flatMap(n => [user('t'), edit(n), result, ...chat, notice]), user('z')];
const seen = show([...session, check]);
assert([1, 2, 3, 4].every(n => seen.includes('work' + n)) && !seen.includes('work0'));
const long = [...x(40, [user('b'), { type: 'assistant', message: { content: [{ type: 'text', text: 'y'.repeat(3000) }] } }]), user('c'), edit(9), check];
const pages = Number(show(long).match(/of (\d+)/)[1]);
assert(pages > 1 && show(long, String(pages)).includes('work9'));
assert(!run([user('a'), ...x(9, [edit(1), notice])]).includes('DUE'));

// A failed launch is no check, typed-ahead messages are seen, summaries are not user turns, a swarm run is not work.
const failed = type => [{ type: 'assistant', message: { content: [{ type: 'tool_use', id: 'e1', name: 'Agent', input: { subagent_type: type } }] } }, { type: 'user', message: { content: [{ type: 'tool_result', tool_use_id: 'e1', is_error: true, content: 'refused' }] } }];
assert(run([...x(6, work), user('b'), ...failed('auditor')]).includes('[AUDIT DUE]'));
assert(show([user('a'), edit(5), ...failed('method-auditor'), check]).includes('work5'));
const typed = { type: 'attachment', attachment: { type: 'queued_command', commandMode: 'prompt', prompt: 'do NOT touch tests', origin: { kind: 'human' } } };
assert(show([user('a'), edit(1), typed, edit(2), check]).includes('USER: do NOT touch tests'));
assert(!run([user('a'), ...x(9, [edit(1), { ...user('summary'), isCompactSummary: true }])]).includes('DUE'));
assert.equal(run(x(9, [user('a'), use('Workflow', { name: 'swarm-research' })])), '');

const sh = command => run(x(6, [user('a'), use('Bash', { command })])).includes('[AUDIT DUE]');
for (const c of ["sed -i 's/a/b/' x.js", "node - <<'E'\nfs.writeFileSync('a.js', t)\nE", 'cat > a.md <<E\nhi\nE', 'echo x >> notes.txt', 'mv a.js b.js', 'Set-Content a.txt hi', 'Remove-Item a.js', 'git -C "C:/a b" commit -m x', 'git checkout -- f', 'git reset --hard', 'sed -Ei s/a/b/ x', 'npx prettier --write .', 'npm install x', 'cat > Makefile', 'if [ -f a ]; then rm a.js; fi', 'find . -name x -delete', 'S=/tmp/a; git commit -m x']) assert(sh(c), c);
for (const c of ['ls -la 2>/dev/null', 'node test.js 2>&1 | head', 'grep -n "a => b" x.js', 'git log --oneline', 'git merge-base a b', 'git show commit', 'git log --grep commit', 'git apply --check p', 'python -c "print(a > 0.5)"', "awk '$1 > 0.5' f", "grep -rn 'writeFileSync(' src", 'echo x > /tmp/a.txt', 'echo x > "$TEMP/a.txt"', 'node -e "if (a > 3) console.log(1)"', 'cat > "C:/Users/u/AppData/Local/Temp/x/scratchpad/t.js" <<E\nE']) assert(!sh(c), c);
// Odd or huge commands must not stall the hook.
for (const c of ['git ' + '-c '.repeat(60), 'git ' + '-c "x" '.repeat(60), 'git ' + '--a-b '.repeat(60), '\n'.repeat(20000), 'x '.repeat(100000)]) { const t = Date.now(); sh(c); assert(Date.now() - t < 1500, c.slice(0, 20)); }
// An audit that was stopped, or died with the app, is not an audit. A finished one is.
const start = (id, type) => [{ type: 'assistant', message: { content: [{ type: 'tool_use', id: 't' + id, name: 'Agent', input: { subagent_type: type } }] } }, { type: 'user', message: { content: [{ type: 'tool_result', tool_use_id: 't' + id, content: [{ type: 'text', text: 'Async agent launched successfully.\nagentId: ' + id + ' (internal ID)' }] }] } }];
const stop = id => [{ type: 'assistant', message: { content: [{ type: 'tool_use', id: 's' + id, name: 'TaskStop', input: { task_id: id } }] } }, { type: 'user', message: { content: [{ type: 'tool_result', tool_use_id: 's' + id, content: JSON.stringify({ message: 'Successfully stopped task: ' + id }) }] } }];
const ended = (id, status) => user('<task-notification>\n<task-id>' + id + '</task-id>\n<status>' + status + '</status>');
const both = [...x(7, work), ...start('a1', 'auditor'), ...start('b2', 'method-auditor')];
assert.equal(run([...both, ended('a1', 'completed'), ended('b2', 'completed')]), '');
const late = (id, status) => ({ type: 'attachment', attachment: { type: 'queued_command', commandMode: 'task-notification', prompt: ended(id, status).message.content } });
assert.equal(run([...both, late('a1', 'completed'), ended('b2', 'completed'), ended('a1', 'stopped'), ...stop('b2')]), '');
for (const end of [[...stop('a1'), ...stop('b2')], [ended('a1', 'stopped'), ended('b2', 'failed')], [late('a1', 'killed'), late('b2', 'failed')]]) {
  assert(run([...both, ...end]).includes('[AUDIT DUE] 7'));
}
const ask = prompt => spawnSync(process.execPath, [path.join(__dirname, 'method-audit-nudge.js')], { input: JSON.stringify({ transcript_path: f, prompt }), encoding: 'utf8' }).stdout.includes('[HARNESS]');
for (const t of ['izzat a smart thing to do', 'this shit feels off', 'ok', '<div> why is this off?', '/c/Users/x/a.png make it look better', '<pasted_content id="1">x</pasted_content id="1"> is this right?']) assert(ask(t), t);
for (const t of ['/coding-harness check this', '/compact', '<command-name>/clear</command-name>', '<agent-message>check this</agent-message>', 'Another session sent a message:\n<cross-session-message from="a">x</cross-session-message>']) assert(!ask(t), t);
fs.rmSync(path.dirname(f), { recursive: true });
console.log('ok');
