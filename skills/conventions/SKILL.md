---
name: conventions
description: The user's programming conventions for any language. Load before you write, change or review program code, unless the edit is trivial. Not for documents, plans or questions.
---

# Conventions

The project's own rules and style win. Do not rewrite code outside the task to fit this list.

- **Encapsulation:** keep data next to the code that changes it, and hide the details. Use a class when something has both state and behavior; otherwise use a function.
- **Composition over inheritance:** build from small parts. Avoid deep class trees.
- **Logic apart from side effects:** keep calculations separate from files, network and screen, so they can be tested alone.
- **Dependencies passed in:** give a module what it needs instead of letting it reach for globals.
- **Clear names:** say what a thing is or does. No unexplained short forms or magic numbers.
- **Small and flat:** one job per function. Return early instead of nesting deeply.
- **Check input at the edges:** validate user input, files and network data where they enter, and do not repeat the same check inside. Still use query parameters and escape output.
- **Comments say why,** not what.
- **Text encoding:** new files are UTF-8 without a BOM. Name the encoding whenever code opens or writes text; never rely on the system default. In an existing file, keep its encoding, BOM and line endings. Accept a BOM in files from outside. Write one only if the program that reads the file needs it, such as Excel for CSV. Use ASCII for names in code and for file names; text for people may use any character.

Use a design pattern only when it makes the code simpler.

**Formatting:** run the project's formatter on what you changed. If a file was not formatted before, format only your lines. If the project has no formatter, match the surrounding code; for a new project, name the usual formatter for that language in your final report. Never reformat a whole repo unasked.
