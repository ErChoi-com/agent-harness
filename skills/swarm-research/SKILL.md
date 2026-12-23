---
name: swarm-research
argument-hint: "[number of researchers] <question>"
description: Research a question with a swarm of cheap workers. Each worker owns one narrow slice, stops when it is answered or its context is full, and gets a second worker only for the parts still missing. A higher-tier model checks the whole result once at the end and writes the report. The user can set the number of researchers, for example "/swarm-research 6 <question>" or "use 10 researchers". Use for "/swarm-research", "swarm this", or a broad overview that needs many sources. Not for a question that a few searches can answer, and not for a choice where a wrong price, date or rule costs the user money, time or safety: one Opus agent does that better, unless the user asks for the swarm.
---

# Swarm research

You plan the slices, start the script and pass on the report. You do not research or write. When the user asks for it, that is their opt-in to run the Workflow tool. If you chose it yourself and it needs more than 5 researchers, ask the user first.

## 1. Set the number of researchers

One researcher owns one narrow slice, and slices do not overlap. If the user gave a number, use exactly that. If not, choose by how dense the question is. Count the parts that need their own sources, and take the lower row when unsure.

| Parts | Researchers | `maxShifts` |
|---|---|---|
| 1 or 2 | None: answer with a few searches (2 if the user typed the skill's name) | 1 |
| 3 or 4 | 3 or 4 | 1 |
| 5 to 8 | 5 to 8 | 2 |
| More than 8 | 8 to 12, small parts grouped | 2 |

Keep private details out of the slices, because researchers put them in web searches.

## 2. Pick models by tier

- `worker`: the lowest tier that calls tools reliably. On Claude: `haiku`.
- `auditor`: a top tier, above the worker. On Claude: `opus`, whatever model the session runs on.
- `browser`: the middle tier. On Claude: `sonnet`, not `haiku`, which read a wrong calculator price and was sure of it. It starts only when a worker meets a page it cannot read, such as a calculator. Leave it out when the session has no `mcp__Claude_Browser__` tools.
- Models the user names win.

## 3. Run

The browser holds about 9 tabs, and the reader needs a free one. If it is nearly full, first close the tabs that you or your finished agents opened. Never close another one.

Tell the user the number, the slices and the models in a few lines. Then call Workflow with `name`: `swarm-research` and `args`: `{ question, date, researchers, parts: ["price", ...], slices: [{ id: "s1", question, scope }], worker, auditor, browser, maxShifts }`.

A researcher stops when its slice is answered or its context is full (about 40,000 tokens). A second one starts only when parts of the slice are still missing or the first one died, and looks up only those. A part that the official pages do not state starts no second one; the auditor looks at it. The script stops a slice when nothing is missing, after two dry researchers in a row, or at `maxShifts`. `parts` in `args` are the short names of the 2 to 6 answers that each slice must give, such as price or size. They decide if a second researcher starts, so name what the user needs and no more. If slices differ, give a slice its own `parts`. Pages the workers cannot read go on one list. One browser reader at a time takes everything on the list, then retires, or earlier when its context is full (about 80,000 tokens). A fresh one takes what is left and what is new. When all of that is done, the auditor checks the whole result once, with up to 20 lookups plus one per slice, and writes the report.

## 4. Report

- Give the user `report` as it is. Do not rewrite or shorten it, and do not read the raw findings or open the pages again. That pays twice for the same work.
- If a reader in `readers` has `died`, say so above the report with the reason.
- If `audited` is false, there is no report. Write a short one from `slices` yourself: answer first, a source for each fact, and what is not settled (`missing`, `not_stated`, `browser`, `leads`, slices with few claims). Say at the top that nobody checked it.

Do not start `auditor` or `method-auditor` for a swarm run.

Without the Workflow tool, do the same by hand: one agent per slice with a 10-call limit and the parts to answer, a second one only for missing parts, then one auditor that also writes the report.
