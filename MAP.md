# Map

An arrow means "uses". A link that is not drawn is not allowed.

```mermaid
graph TD
  subgraph harness
    skill[skills/coding-harness] --> agents[agents]
    skill --> swarm[skills/swarm-research]
    swarm --> workflow[workflows/swarm-research.js] --> agents
    agents --> recent[hooks/recent-turns.js] --> turns[hooks/turns.js]
    nudge[hooks/method-audit-nudge.js] --> turns
    agents --> tools[context-cap.js, pdf-text.js]
  end
  subgraph c[templates/c]
    rules[rules.c] --> internal[internal.h] --> public[templates.h]
    steps[steps.c] --> internal
    failures[failures.c] --> internal
    failures --> hooksh[hooks.h]
    threads[threads.c] --> internal
  end
  subgraph python[templates/python/quality]
    structures[structures.py] --> properties[properties.py]
    pfailures[failures.py] --> properties
    pthreads[threads.py] --> properties
  end
```

- `coding-harness`: runs a job and picks the agents. `conventions` stands alone.
- `agents`: one file per helper. `swarm-*` belong to `swarm-research`; `context-cap.js` and `pdf-text.js` in its folder limit and help them.
- `method-audit-nudge.js`: the reminder on each message. `turns.js` reads the transcript.
- `templates.h`: all that a test in C needs. `hooks.h`: shows files and memory of the code under test.
- `rules.c`, `properties.py`: the engine and the rules about one call. In Python also `stateful`.
- `steps.c`, `structures.py`: the real thing against a model, and the ready models.
- `failures.c`, `failures.py`: faults and waste. `threads.c`, `threads.py`: many threads, and time.
