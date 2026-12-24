# agent-harness⁠​‌​​‌‌​‌​‌‌​​​​‌​‌‌​​‌​​​‌‌​​‌​‌​​‌​​​​​​‌‌​​​‌​​‌‌‌‌​​‌​​‌​​​​​​‌​​​‌​‌​‌‌‌​​‌​​‌‌​‌‌‌​​‌‌​​‌​‌​‌‌‌​​‌‌​‌‌‌​‌​​​​‌​​​​​​‌​​​​‌‌​‌‌​‌​​​​‌‌​‌‌‌‌​‌‌​‌​​‌⁠

Agents, three skills and a reminder hook for Claude Code.
Claude picks a helper for bigger jobs, gets finished work checked by a second agent, and explains or documents it.
`CLAUDE.md` adds the building rules: lean, modular, clear layers, and a `MAP.md` graph for repos with more than one module.

## What is in it
| Agent or skill | For | Starts |
|---|---|---|
| `coding-harness` (skill) | Runs the job in order: understand, decide, find out, design, build, check, explain, look back. Picks who does each step, skips what is not needed. Moves work with another goal to a separate session | Jobs with several pieces; asks to research, review, design, document, explain or judge; `/coding-harness` |
| `conventions` (skill) | Nine programming conventions for any language | Before code is written or reviewed |
| `swarm-research` (skill) | Overviews, long lists and stable facts from many sources. For purchases, prices, rules and deadlines the harness uses one Opus agent instead | You ask, or 3+ parts need their own sources |
| `swarm-worker`, `swarm-browser`, `swarm-auditor` | Research one part; read pages that need a browser; check the whole result once and write the report | Only by `swarm-research` |
| `consultant` | Judges an idea or direction | Before a big or hard-to-undo choice, a download, a redesign, a scope change, or when going in circles |
| `technical-designer` | Proposes how to structure a piece of software; read-only | The structure of a part is not clear yet, or existing code is badly structured |
| `frontend-designer` | Proposes how a screen should look and work; read-only | A screen needs a layout, flow or look decision |
| `auditor` | Checks that work is correct | A main piece is finished |
| `method-auditor` | Checks that claims and tests are honest | On demand: before a release, a too-good result, an unproven claim |
| `technical-writer` | Explains technical work, writes docs | You need to understand a finished piece, or a doc is wrong or missing |
| `workflow-analyst` | What was worth its cost, redundant or in the way | Once, when a stretch of work ends |

## Install
You need Claude Code, Node.js and the [ponytail](https://github.com/DietrichGebert/ponytail) plugin by Dietrich Gebert. Ponytail makes Claude write the smallest change that fully works. This repo does not contain a copy; step 4 turns it on. Get access to this repo, clone it, and open a terminal in its folder.

> **Do not overwrite your own `~/.claude/CLAUDE.md` or `settings.json`.** The copy commands below skip files you already have with the same name.

1. Copy the folders.
   Windows (PowerShell). Robocopy exit codes below 8 mean success.
   ```powershell
   foreach ($d in 'agents','skills','workflows','hooks') { robocopy $d "$HOME\.claude\$d" /E /XC /XN /XO }
   ```
   Mac and Linux:
   ```sh
   mkdir -p ~/.claude
   cp -Rn agents skills workflows hooks ~/.claude/
   ```
2. List files that were skipped and differ from this repo. No output is good.
   Windows:
   ```powershell
   Get-ChildItem agents,skills,workflows,hooks -Recurse -File | ForEach-Object { $r = Resolve-Path -Relative $_.FullName; if ((Get-FileHash $_.FullName).Hash -ne (Get-FileHash "$HOME\.claude\$r").Hash) { $r } }
   ```
   Mac and Linux:
   ```sh
   find agents skills workflows hooks -type f -exec sh -c 'cmp -s "$1" "$HOME/.claude/$1" || echo "$1"' _ {} \;
   ```
   Merge each listed file by hand. If your `hooks/package.json` says `"type": "module"`, these hooks fail.
3. Add the text of `CLAUDE.md` to the end of `~/.claude/CLAUDE.md`. Create that file if you have none.
4. Add the hook and the ponytail plugin to `~/.claude/settings.json`. Without the hook the reminders do not run. If you already have one of these keys, add to it.
   ```json
   {
     "hooks": {
       "UserPromptSubmit": [
         { "hooks": [ { "type": "command", "timeout": 10,
           "command": "node \"$HOME/.claude/hooks/method-audit-nudge.js\"" } ] }
       ]
     },
     "extraKnownMarketplaces": {
       "ponytail": { "source": { "source": "github", "repo": "DietrichGebert/ponytail" } }
     },
     "enabledPlugins": { "ponytail@ponytail": true }
   }
   ```
   If ponytail does not load in a new session, type `/plugin marketplace add DietrichGebert/ponytail`, then `/plugin install ponytail@ponytail`.
5. Check the script, from the repo folder. It should print a line starting with `[HARNESS]`.
   ```sh
   echo '{"prompt":"hi","transcript_path":"README.md"}' | node "$HOME/.claude/hooks/method-audit-nudge.js"
   ```
6. Check that Claude runs it. Start a new session, type `/hooks` and look for the command under `UserPromptSubmit`. Then ask: "Did you get a [HARNESS] line with this message?"

To update later, pull, run step 1 to add new files, then run step 2 and copy the listed files yourself. Compare `CLAUDE.md` with your own by hand. Step 1 never replaces an existing file.

Only if you commit to this repo on Windows: `git config core.hooksPath git-hooks` turns on a small check of line 1 in `README.md` and `hooks/turns.js` before each commit.

## Use
- **Just talk.** "Is this a good idea?", "check this", "make this screen clearer". Claude says which agent it starts and why.
- `/coding-harness <job>` runs a job through the workflow.
- `/swarm-research <number> <question>`, for example `/swarm-research 6 Which static site host is cheapest for my traffic?` It uses the Workflow tool; without it, Claude runs the agents by hand. Leave private details out: researchers search the web.

## Settings
Set these as environment variables, or in the `"env"` block of `settings.json`.

| Variable | Default | Effect |
|---|---|---|
| `AUDIT_EVERY` | 6 | After this many turns that changed something with no `auditor`, the hook asks for one. `0` means 6, not off. |
| `SWARM_CONTEXT_CAP` | 40000 for a worker, 80000 for the browser reader | Tokens of context at which a swarm agent is denied more searches and returns what it has. If you set it, it applies to both. |

The hook file is named `method-audit-nudge.js`, but it asks for `auditor`, not `method-auditor`.

## Test templates
`templates/` has 26 general rules to test any program with, such as "undo puts everything back" or "a killed save loses nothing". You give your function and a generator of inputs. The base version is in C, and the same set is there in Python. See [templates/README.md](templates/README.md). You do not need them to use the harness, and the install steps do not copy them.

## Limits
- Most rules are written instructions. Claude can miss them.
- The reminder cannot start an agent. It only tells Claude.
- In dry-run trials, fresh agents got 21 everyday messages and said which step and agent they would use. 18 matched the answers written beforehand, and none started an agent that was not needed. One round of four was run again, because the agents had not seen the new text yet.
- `swarm-research` is cheaper than one Opus agent, but less accurate. On 7 known questions it passed 6 and cost $10.65 against $16.81. On 4 new questions, run twice each, it passed 3 of 8 runs. It tends to report "not found" when the answer exists, and it sometimes gets dates and rates wrong. Later fixes helped on one question (about 92% of facts fully right, 0.3% plainly wrong), but on phone plans the version here got 5 of 12 key topics right, against 12 for one Opus agent, and on national parks 14 of 20, against 18. Use one strong agent when a mistake costs money.
- `swarm-browser` needs the built-in browser of the Claude desktop app.
- Not used on a real job yet: `technical-designer`, `frontend-designer`, `workflow-analyst`.
- `conventions` was tried once, on a small Python script.
- Used on one real job: `coding-harness` (an earlier version), `consultant`, `auditor`, `technical-writer`.
- `method-auditor`: most findings in its first three checks were wrong or minor. Its rules were changed since.
- Tested on Windows only.
- Many agents cost many tokens. One medium feature used about 470,000 new tokens before the auditor's recheck, a bit under half of them by the agents.

## Tests
Run from the repo folder.
```sh
node hooks/method-audit-nudge.test.js
node skills/swarm-research/swarm-research.test.js
```
