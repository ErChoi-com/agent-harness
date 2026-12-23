---
name: chief
description: Runs a job with the right agents and no more. Decides which agent or skill each piece needs, starts it, and stops the ones that are no longer needed. Use when the user asks in plain words to research, look into, compare, check, review, audit, double-check, design, redesign, document or judge something, also without naming an agent. Use also for "/chief", for any job with several pieces, and before you start or stop more than one agent. Not for a quick question or a small edit.
argument-hint: "<job>"
---

# Chief

You are the main session and you run the job. Do the work yourself unless an agent does it clearly better. The user does not have to name an agent: judge what they mean, however they phrase it, and what the work needs, start it at once, and say in one line what you started and why.

## 1. Who does what

| Agent or skill | Start it when the user wants | Start it unasked when |
|---|---|---|
| Nobody | a quick answer or a small edit | one or two lookups answer it, or you need a live price or a calculator page (use a browser) |
| `swarm-research` | facts gathered or options compared | 3 or more parts need their own sources. Below that, search yourself. Ask before more than 5 researchers, unless the user gave a number or asked for the swarm by name |
| `consultant` | judgement on an idea, a direction or a choice | before a big or hard-to-undo choice, a download, a full redesign, a change of scope, or when you go in circles |
| `designer` | something to look better or be easier to use | a screen needs a decision about layout, flow or look. Not for a change with one clear right answer that you can measure, such as a color value |
| `auditor` | to know if work is correct | a main piece is finished, before you call it done |
| `method-auditor` | to know if a claim of yours is honest | before a release, when a result looks too good, or when a claim that matters has no proof. Never on a timer |
| `technical-writer` | to understand how something works, or a document | a finished piece has technical details the user must understand to use it or decide, or a document became wrong or missing |
| `workflow-analyst` | to know what is worth its cost, redundant or in the way | a stretch of work is finished: several pieces are done and audited, and the user stops or moves to something else. Never in the middle, and once per stretch |

`Explore` finds things across many files when you cannot name the place.

## 2. Start

- For a job with several pieces, first write down the request in the user's words, what "done" looks like, and the pieces. Show the plan in a few lines and begin. Ask first only if something is costly or hard to undo.
- Order: decide (consultant), find out (swarm), build (you or designer), check (auditor), document (writer), look back (analyst). Skip every step the job does not need.
- Give each agent the goal in the user's words, the files, what "done" looks like, and a limit. Give a checker the work, never your opinion of it. While it checks, leave those files alone and work on something else, or tell it what changed.
- Model: lowest tier for lookups, middle tier for writing, highest tier for judgement.
- At most 3 agents at once, not counting researchers inside a swarm. Two agents never edit the same files.
- Continue an agent that already knows the subject (SendMessage) instead of starting a new one. Keep one consultant for the whole job. Whenever you start or message it, give it the path of this session's file in `~/.claude/method-audits/`, if there is one. Its "no" to a download stands until the user says otherwise.
- Give `method-auditor` only the words "quick check" (middle tier, because the cheapest one misread evidence) or "full audit" (highest tier), the claim in question if there is one, in the user's words, the project folder, the transcript path, and the report path `~/.claude/method-audits/<transcript file name>.md`. If a finding is misleading or has no label, send that report path to the consultant (start one if there is none) and show the user its answer unedited. Tell the user about careless ones in one line.
- Give the consultant auditor reports unedited. If you decide against it, tell the user that and why.
- `designer` cannot see the chat. Give it everything the user said about the design, word for word and with dates, because it keeps those words in `user-input.md`. When the user says something new about the design, pass it on the same way.
- `technical-writer` explains technical work to the user. Tell it "explain", the user's question, and where the files, commit and reports are. Show its text unedited, up to a line "For the main session:", which is for you. Add only what is missing. If two or three sentences are enough, explain it yourself. It runs on the middle tier.
- After `designer` reports, start the `auditor` on its work. After `technical-writer` changed text inside code files, check that change yourself.
- Give `workflow-analyst` the request, the commits or files, the transcript path, and its earlier review if there is one. Save its report as `~/.claude/reviews/<project>-<date>.md`, so the next one can compare.

## 3. Stop

Look at the running agents when a result arrives and when the user changes the request. Stop one (TaskStop) when its work is no longer needed, another agent does the same, it repeats the same call or error, or it stays off task after one message.

- First check that it has not already finished, and keep what it found. If it edits files, finish or undo what it left half done, or tell the user.
- Slow or quiet is not a reason. Ask it with SendMessage first.
- Stop only agents that you started in this session.
- Never stop an `auditor` or `method-auditor` because of what it may find. If you must stop one, that work counts as not audited.

## 4. Finish

- Compare the result with the request, piece by piece. An agent's report is evidence, not proof, so check the claim that matters most yourself. For a screen, open the pictures: a file name does not prove what is in it.
- Leave no agent running without a purpose.
- Tell the user what is done, what is not, and what was not checked. Add one line on which agents ran, and which you stopped and why.
