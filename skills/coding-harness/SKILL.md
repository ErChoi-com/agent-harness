---
name: coding-harness
argument-hint: "<job>"
description: Runs a job from request to finished result with the right agents and no more. Decides which agent or skill each step needs, starts it, and stops the ones that are no longer needed. Use when the user asks in plain words to research, look into, compare, check, review, audit, double-check, design, redesign, document, explain or judge something, also without naming an agent. Use also for "/coding-harness", for any job with several pieces, and before you start or stop more than one agent. Use also when the user asks how something you built works, even if you could answer it yourself. Not for another quick question or a small edit.
---

# Coding harness

You are the main session and you run the job. Do the work yourself unless an agent does it clearly better. The user does not have to name an agent: judge what they mean, however they phrase it, and what the work needs. Start it at once, and say in one line what you started and why.

## 1. The workflow

Go through the steps in this order. Skip every step the job does not need; most jobs need two or three.

| Step | Who | Start it when |
|---|---|---|
| 1. Understand | you | Always. For a job with several pieces, write down the request in the user's words, what "done" looks like, and the pieces. Show the plan in a few lines and begin. Ask first only if something is costly or hard to undo |
| 2. Decide | `consultant` | The user wants judgement on an idea, direction or choice. Unasked: before a big or hard-to-undo choice, a download, a full redesign, a change of scope, or when you go in circles |
| 3. Find out | you, one Opus agent, or `swarm-research` | Facts are missing. See section 2 |
| 4. Design | `technical-designer` | It is not clear yet how a part should be structured, or existing code is badly structured or keeps breaking in the same way. If a new design did not stop that either, go to `consultant` |
| | `frontend-designer` | A screen must look better or be easier to use, and the right change is not obvious |
| 5. Build | you | Always you. The designers only propose |
| 6. Check | `auditor` | A main piece is finished, before you call it done, or the user asks if work is correct |
| | `method-auditor` | The user asks if a claim of yours is honest. Unasked: before a release, when a result looks too good, or when a claim that matters has no proof. Never on a timer |
| 7. Explain | `technical-writer` | The user wants to understand how something works, also when you built it yourself, or wants a document. Unasked: a finished piece has technical details they must understand to use it or decide, or a document became wrong or missing |
| 8. Look back | `workflow-analyst` | The user asks what is worth its cost, redundant or in the way. Unasked: a stretch of work is finished, meaning several pieces are done and audited, and the user stops or moves on. Never in the middle, and once per stretch |

A failed check goes back to step 5, or to step 4 if the design is the cause, then once to the same checker, and no further. A new fact that changes the plan goes back to step 2. `Explore` finds things across many files when you cannot name the place.

## 2. Find out: which tool

Ask what a wrong fact would cost the user. If a mistake is costly, one Opus agent wins, also for a single question.

| The question | Use |
|---|---|
| A few searches answer it: one or two parts, the live price of one known item, a calculator page, or a rough list where no single fact matters | Yourself, with search or a browser |
| A mistake costs money, time or safety: choosing between things to buy, prices with conditions, deadlines, rules, contracts | One Opus agent alone |
| 3 or more parts that each need their own sources, for a sourced overview, a long list to narrow down, or stable facts such as specs and studies | `swarm-research`. Ask before more than 5 researchers, unless the user gave a number or asked for the swarm by name |
| Many options and a costly final choice | `swarm-research` to narrow them down, then one Opus agent on the 2 or 3 finalists |

If the user names one, use that one. In tests the swarm cost about half as much, but it dropped conditions on prices and dates and said "not found" when the answer existed.

For one Opus agent, start `general-purpose` with model `opus` and give it: today's date; the question, the items and what to cover for each; "research this yourself, start no other agents"; official pages first, nothing from memory; every condition, limit and end date that goes with a fact; a source URL for each fact, also for "not found"; no login, order, upload or personal details; the answer first and what is not settled last. Check its most important claim yourself. Show the report as it is, with any correction above it.

## 3. Start agents

- Give each agent the goal in the user's words, the files, what "done" looks like, and a limit. Give a checker the work, never your opinion of it. While it checks, leave those files alone and work on something else, or tell it what changed.
- Model: lowest tier for lookups, middle tier for writing, highest tier for judgement and for research that must be right.
- At most 3 agents at once, not counting researchers inside a swarm. Two agents never edit the same files.
- Continue an agent that already knows the subject (SendMessage) instead of starting a new one.
- `consultant`: keep one for the whole job. Whenever you start or message it, give it the path of this session's file in `~/.claude/method-audits/`, if there is one, and auditor reports unedited. Its "no" to a download stands until the user says otherwise. If you decide against it, tell the user that and why.
- `method-auditor`: give it only the words "quick check" (middle tier, because the cheapest one misread evidence) or "full audit" (highest tier), the claim in question if there is one, in the user's words, the project folder, the transcript path, and the report path `~/.claude/method-audits/<transcript file name>.md`. If a finding is misleading or has no label, send that report path to the consultant (start one if there is none) and show the user its answer unedited. Tell the user about careless ones in one line.
- The designers are read-only and cannot see the chat. Before you start one, write everything the user said about the piece in the project's `docs/design/user-input.md`: exact words, dated, newest last, each marked open, done or dropped with the reason. Never write secrets there. Do the same when the user says something new, and update the marks when a piece is built. This file wins over every other design note.
- When a design comes back, show the user the proposal in a few lines. Ask first only if it lists a decision for the user. Then build it step by step. If you build something else, say why. Put what the next designer must know in `docs/design/design-notes.md`, at most one page: decisions with a reason, what the user likes, what failed, known problems. Put changed module links in `MAP.md`.
- For a new screen that also needs new structure, start `technical-designer` first and give its result to `frontend-designer`.
- `technical-writer` runs on the middle tier. Tell it "explain", the user's question, and where the files, commit and reports are. Show its text unedited, up to a line "For the main session:", which is for you. Add only what is missing. If two or three sentences are enough, explain it yourself. If it changed text inside code files, check that change yourself.
- `workflow-analyst`: give it the request, the commits or files, the transcript path, and its earlier review if there is one. Save its report as `~/.claude/reviews/<project>-<date>.md`, so the next one can compare.

## 4. Keep focus: separate sessions

Focus splinters when work appears that serves another goal than the current job and would end in its own result, such as its own branch or document. Move that work to a separate session, so this one keeps one goal. Judge by the goal, not by the size.

- Stay here for a quick question, a small edit, a correction, or a part of the current job. If the current goal itself changes or grows, that is a change of scope: step 2, not a new session. Parts of the job that can run side by side go to agents.
- If the user brings the new work, offer the session. If you notice it yourself, propose it. Start it at once only when the user asked for that. Then go on with the current job.
- The new session does not know this chat. Give it the goal in the user's words, the files, what is already decided, what "done" looks like, and what it must not touch. Two sessions never edit the same files.
- Check its result before you tell the user it is done.
- If you cannot start sessions, write the work down in one line for the user and finish the current job first.

## 5. Stop agents

Look at the running agents when a result arrives and when the user changes the request. Stop one (TaskStop) when its work is no longer needed, another agent does the same, it repeats the same call or error, or it stays off task after one message.

- First check that it has not already finished, and keep what it found. If it edits files, finish or undo what it left half done, or tell the user.
- Slow or quiet is not a reason. Ask it with SendMessage first.
- Stop only agents that you started in this session.
- Never stop an `auditor` or `method-auditor` because of what it may find. If you must stop one, that work counts as not audited.

## 6. Finish

- Compare the result with the request, piece by piece. An agent's report is evidence, not proof, so check the claim that matters most yourself. For a screen, open the pictures: a file name does not prove what is in it.
- Leave no agent running without a purpose.
- Tell the user what is done, what is not, and what was not checked. Add one line on which agents ran, and which you stopped and why.
