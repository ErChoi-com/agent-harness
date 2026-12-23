// UserPromptSubmit: on each typed message, one line that points to the coding-harness skill. After enough turns that changed something without an auditor, ask for one. The method-auditor runs only on demand (see coding-harness).
const fs = require('fs');
const { read, launches, workTurns } = require('./turns');
const AUDIT_EVERY = Number(process.env.AUDIT_EVERY) || 6;

try {
  const input = JSON.parse(fs.readFileSync(0, 'utf8'));
  // Claude judges the meaning, so there is no word list. Slash commands and messages from agents or the app are not typed requests.
  if (input.prompt && !/^\s*(\/[\w:-]+(\s|$)|<(local-)?command)|<(agent-message|cross-session-message|task-notification|side-sessions-event)\b/.test(input.prompt)) process.stdout.write('[HARNESS] Judge what the user means, not the words. If it needs more than a quick answer or edit, let the coding-harness skill decide which step and agent fit, if any.\n');
  const blocks = read(input.transcript_path);
  const since = agent => workTurns(blocks.slice((launches(blocks, agent).at(-1) ?? -1) + 1));
  const unaudited = since('auditor');
  if (unaudited >= AUDIT_EVERY) process.stdout.write(
    `[AUDIT DUE] ${unaudited} turns with changes and no auditor. The user wants every session audited as it works. ` +
    'Start the auditor agent in the background on the work since the last audit, as ~/.claude/CLAUDE.md says. If a piece is half built, wait until it is ready and say so.\n');
} catch (e) {
  process.stderr.write(`audit hook: ${e.message}\n`);
}
