// node recent-turns.js <transcript.jsonl> [page]
// For the method-auditor's quick check: everything between the previous check and the start of this one, in short form.
const { read, launches } = require('./turns');
const PAGE = 25000; // stays under the shell tool's output limit
const [file, page = '1'] = process.argv.slice(2);
const cut = (s, max) => (s.length > max ? `${s.slice(0, max)} …[cut ${s.length - max} chars]` : s);
const blocks = read(file);
const starts = launches(blocks, 'method-auditor');
const from = starts.length > 1 ? starts.at(-2) + 1 : 0;
const text = blocks.slice(from, starts.at(-1)).map(({ role, block: b, newTurn }) => {
  if (b.type === 'text' && role === 'user') return `${newTurn ? '\n=====\nUSER' : 'NOTICE'}: ${cut(b.text, 1500)}`;
  if (b.type === 'text') return `CLAUDE: ${cut(b.text, 4000)}`;
  if (b.type === 'tool_use') return `CALL ${b.name}: ${cut(JSON.stringify(b.input), 500)}`;
  if (b.type === 'tool_result') return `RESULT${b.is_error ? ' (error)' : ''}: ${cut(typeof b.content === 'string' ? b.content : (b.content || []).map(x => x.text || `[${x.type}]`).join('\n'), 500)}`;
  return '';
}).filter(Boolean).join('\n');
const pages = Math.max(1, Math.ceil(text.length / PAGE));
console.log(`[page ${page} of ${pages}, oldest first]`);
console.log(text.slice((page - 1) * PAGE, page * PAGE));
