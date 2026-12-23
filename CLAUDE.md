# How to build

- **Lean:** write the least that fully solves the task. Fix the root cause, not the symptom.
- **Modular:** each module has one job and a small public interface. Other modules use only that interface.
- **Hierarchy:** every module has one clear place in the layers. Higher layers use lower ones, never the reverse and never in circles.
- **Map:** each of the user's repos with more than one module has a `MAP.md`: a small Mermaid graph of the modules in their layers with the allowed links, and one line per module. Not every file. Read it before you change how modules connect, and update it in the same commit. If it is missing, add it with your first change of that kind.
- **Consistent:** follow the project's style and reuse what exists. Keep each fact in one place.
- **Honest:** show errors. Never fake data or weaken a test.
- **Code:** load the `conventions` skill before you write or review program code, unless the edit is trivial.

A project's own `CLAUDE.md` wins over these, except over **Honest**.

# Checks on agent work

- **Every session that changes something gets audited as it works.** After each main piece (a feature, a fix, a finished step of a plan) and before you call it done, start the `auditor` agent. Give it the task in the user's words and the diff or files, not your conclusion. Skip it for chat, questions, trivial edits and `swarm-research` runs, which have their own auditor.
- Run it in the background and keep working on parts that do not depend on the result. Do not tell the user the piece is done until the audit is back, or say plainly that it is not audited yet.
- Fix must-fix findings at the root cause. Then send the repairs back to the same auditor once with SendMessage. No more rounds after that. Tell the user how many smaller faults are left.
- When a job has a `consultant`, it leads on priorities and direction. You may decide otherwise, but tell the user that you did and why. The user has the final say. The auditor decides nothing; it reports.
- Skipped or unchecked never counts as passed.
- For a job with several pieces, before you start more than one agent, or when work with another goal appears, load the `coding-harness` skill.
