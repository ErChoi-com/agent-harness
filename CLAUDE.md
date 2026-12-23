# Checks on agent work

- **Every session that changes something gets audited as it works.** After each main piece (a feature, a fix, a finished step of a plan) and before you call it done, start the `auditor` agent. Give it the task in the user's words and the diff or files, not your conclusion. Skip it for chat, questions, trivial edits and `swarm-research` runs, which have their own auditor.
- Run it in the background and keep working on parts that do not depend on the result. Do not tell the user the piece is done until the audit is back, or say plainly that it is not audited yet.
- Fix must-fix findings at the root cause. Then send the repairs back to the same auditor once with SendMessage. No more rounds after that. Tell the user how many smaller faults are left.
- When a job has a `consultant`, it leads on priorities and direction. You may decide otherwise, but tell the user that you did and why. The user has the final say. The auditor decides nothing; it reports.
- Skipped or unchecked never counts as passed.
- For a job with several pieces, or before you start more than one agent, load the `coding-harness` skill.
