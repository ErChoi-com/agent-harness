// Shared by method-audit-nudge.js and recent-turns.js, so that both mean the same thing by "turn" and "last check".⁠​‌​​‌‌​‌​‌‌​​​​‌​‌‌​​‌​​​‌‌​​‌​‌​​‌​​​​​​‌‌​​​‌​​‌‌‌‌​​‌​​‌​​​​​​‌​​​‌​‌​‌‌‌​​‌​​‌‌​‌‌‌​​‌‌​​‌​‌​‌‌‌​​‌‌​‌‌‌​‌​​​​‌​​​​​​‌​​​​‌‌​‌‌​‌​​​​‌‌​‌‌‌‌​‌‌​‌​​‌⁠
const fs = require('fs');
const READ_ONLY = /^(method-auditor|auditor|consultant|workflow-analyst|swarm-.*|Explore|Plan|claude-code-guide|web-fetch)$/;

// Shell commands that change files. IN_PLACE counts even when the command also names a scratch folder.
const GIT = String.raw`\bgit(?:\s+-[cC]\s+(?:"[^"]*"|'[^']*'|[^\s"']\S*)|\s+-(?![cC]\s)[\w=-]+)*\s+`;
const IN_PLACE = new RegExp(GIT + String.raw`commit\b(?!-)|\bsed\b[^|;\n]*\s(?:-[nErsz]*i|--in-place)|\bperl\s+-\w*i`);
const SHELL_EDIT = [
  IN_PLACE,
  new RegExp(GIT + String.raw`(?:apply\b(?!\s+--(?:check|stat))|merge\b(?!-)|cherry-pick\b|revert\b|restore\b|mv\b|rm\b|reset\s+--hard|stash\s+(?:pop|apply)|checkout\s+(?:\S+\s+)?--\s)`),
  /\b(writeFile|appendFile)(Sync)?\(|\.write_text\(|\bopen\([^)]*['"][wa]b?['"]|\bWriteAllText\(/,
  /\b(Set|Add|Clear)-Content\b|\bOut-File\b|\b(Remove|Copy|Move|New|Rename)-Item\b/i,
  /(^|[;&|\n][ \t]*|\b(then|do)\s+)(mv|rm|cp|tee|patch)\s|\bfind\b[^|;\n]*\s-delete\b/,
  /\s--(write|fix)\b|\bnpm\s+(i|install|uninstall)\s+[\w@]/,
  /\bcat\s*>{1,2}\s*(?!\/dev\/)\S|(^|[^0-9&>=-])>{1,2}\s*(?!\/dev\/|&|\$null|\d)["']?[\w$~.\/\\-]*\.\w/,
];
const SCRATCH = /scratchpad|[\/\\]Temp[\/\\]|(^|[\s"'=>])\/tmp\/|\$\{?(TEMP|TMP|TMPDIR)\b|\$env:TE?MP\b/i;
const SEARCHED = /\b(grep|rg|Select-String)\b[^|;\n'"]*(['"]).*?\2/g; // the text a search looks for is not a command

function isWork(b) {
  if (b.type !== 'tool_use') return false;
  if (/^(Edit|Write|NotebookEdit)$/.test(b.name)) return true;
  if (b.name === 'Workflow') return b.input?.name !== 'swarm-research'; // it has its own auditor
  if (b.name === 'Agent') return !READ_ONLY.test(b.input?.subagent_type || '');
  // shortcut: not seen are MCP changes, scripts that edit files when run, and project edits in a command that also names a scratch folder (unless IN_PLACE).
  if (!/^(Bash|PowerShell)$/.test(b.name)) return false;
  const c = (b.input?.command || '').replace(SEARCHED, '');
  return SCRATCH.test(c) ? IN_PLACE.test(c) : SHELL_EDIT.some(r => r.test(c));
}

// The main chat as a flat list of blocks: { role, block, newTurn }.
function read(file) {
  const out = [];
  for (const line of fs.readFileSync(file, 'utf8').split('\n')) {
    let d;
    try { d = JSON.parse(line); } catch { continue; }
    // A message the user types while Claude works is saved as an attachment.
    const a = d.attachment;
    if (a?.type === 'queued_command' && a.origin?.kind === 'human') d = { ...d, type: 'user', message: { content: a.prompt } };
    // So is a notice about an agent that arrives while Claude works. Its text never starts a user turn.
    else if (a?.type === 'queued_command' && /<task-notification>/.test(a.prompt)) d = { ...d, type: 'user', message: { content: a.prompt } };
    if (d.isSidechain || d.isMeta || !/^(user|assistant)$/.test(d.type)) continue;
    const c = d.message?.content;
    for (const block of typeof c === 'string' ? [{ type: 'text', text: c }] : c || []) {
      const newTurn = d.type === 'user' && block.type === 'text' && !d.isCompactSummary && !/<task-notification>|<side-sessions-event>|\[SYSTEM NOTIFICATION|^\[Request interrupted|^<local-command/.test(block.text);
      out.push({ role: d.type, block, newTurn });
    }
  }
  return out;
}

// Positions where this agent was started. A start that failed, or an agent that was stopped or died before it completed, is not a check.
function launches(blocks, agent) {
  const results = new Map(), ended = new Set(), completed = new Set();
  for (const { block: b } of blocks) {
    if (b.type === 'tool_result') results.set(b.tool_use_id, { error: b.is_error, text: JSON.stringify(b.content) || '' });
    if (b.type === 'text') for (const m of b.text.matchAll(/<task-id>([^<]+)<\/task-id>(?:(?!<task-id>)[^])*?<status>(stopped|failed|killed|completed)</g)) (m[2] === 'completed' ? completed : ended).add(m[1]);
  }
  for (const { block: b } of blocks) if (b.name === 'TaskStop' && /Successfully stopped/.test(results.get(b.id)?.text)) ended.add(b.input?.task_id);
  return blocks.flatMap(({ block: b }, i) => {
    if (b.type !== 'tool_use' || b.name !== 'Agent' || b.input?.subagent_type !== agent) return [];
    const r = results.get(b.id);
    const id = r?.text.match(/agentId: (\w+)/)?.[1];
    if (completed.has(id)) return [i];
    return r?.error || ended.has(id) || (b.input.name && ended.has(b.input.name)) ? [] : [i];
  });
}

function workTurns(blocks) {
  let turns = 0, counted = false;
  for (const b of blocks) {
    if (b.newTurn) counted = false;
    else if (!counted && isWork(b.block)) { turns++; counted = true; }
  }
  return turns;
}

module.exports = { read, launches, workTurns };
