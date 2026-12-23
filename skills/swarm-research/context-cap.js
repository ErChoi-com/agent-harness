// PreToolUse hook for swarm-worker and swarm-browser: denies more research once the agent's real context passes the cap.
// The cap is the first argument, or 40000.
const fs = require('fs');
const path = require('path');
const CAP = Number(process.env.SWARM_CONTEXT_CAP) || Number(process.argv[2]) || 40000;

function findTranscript(input) {
  if (!input.agent_id || !input.transcript_path) return null;
  const dir = path.join(input.transcript_path.replace(/\.jsonl$/, ''), 'subagents');
  const name = `agent-${input.agent_id}.jsonl`;
  const hit = fs.readdirSync(dir, { recursive: true }).find(f => path.basename(f) === name);
  return hit ? path.join(dir, hit) : null;
}

function contextTokens(file) {
  const lines = fs.readFileSync(file, 'utf8').split('\n');
  for (let i = lines.length - 1; i >= 0; i--) {
    if (!lines[i].includes('"usage"')) continue;
    try {
      const u = JSON.parse(lines[i]).message.usage;
      return u.input_tokens + (u.cache_read_input_tokens || 0) + (u.cache_creation_input_tokens || 0) + (u.output_tokens || 0);
    } catch {}
  }
  return 0;
}

try {
  const input = JSON.parse(fs.readFileSync(0, 'utf8'));
  const file = findTranscript(input);
  if (!file) throw new Error('worker transcript not found');
  const used = contextTokens(file);
  if (used >= CAP) {
    process.stdout.write(JSON.stringify({ hookSpecificOutput: {
      hookEventName: 'PreToolUse',
      permissionDecision: 'deny',
      permissionDecisionReason: `CONTEXT_CAP: ${used} of ${CAP} tokens used. Your shift is over. Return your findings now, and name every part you did not finish in the field for it.`,
    } }));
  }
} catch (e) {
  // Fails open: the worker keeps going, still bound by the call limit in its prompt.
  process.stderr.write(`swarm context cap not enforced: ${e.message}\n`);
  process.exitCode = 1;
}
