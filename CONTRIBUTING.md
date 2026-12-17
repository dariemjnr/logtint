# Contributing to logtint

Thanks for helping. This guide covers how to build, test and send a change.

Everyone who takes part, in issues, pull requests or anywhere else in the
project, is expected to follow the [Code of Conduct](CODE_OF_CONDUCT.md).

## Reporting a bug

Open an issue with:

- what you ran (the full command),
- a few lines of the log that show the problem (remove anything private),
- what you expected and what you got,
- your OS and compiler (`cc --version`).

## Building and testing

```sh
make            # build ./logtint
make test       # unit tests (tests/unit.c) and command-line tests (tests/cli.sh)
make sanitize   # rebuild with AddressSanitizer and UBSan, then run the tests
```

Please run `make test` before sending a pull request. CI runs the same tests
on Linux (gcc and clang) and macOS, plus the sanitizer build.

## Code layout

| File | Purpose |
| --- | --- |
| `src/level.c` | Finding the level of a line |
| `src/filter.c` | Keyword and level filters |
| `src/output.c` | Writing lines with color and highlights |
| `src/source.c` | Reading files and stdin, following, truncation and rotation |
| `src/main.c` | Command-line options |
| `tests/unit.c` | Unit tests for the modules above |
| `tests/cli.sh` | End-to-end tests of the binary |
| `man/logtint.1` | Man page |
| `docs/demo/render.py` | Makes `docs/demo.gif` from real logtint output |

## Updating the demo GIF

When output changes, rebuild the GIF at the top of the README. It needs
Python 3, Pillow and the DejaVu Sans Mono font:

```sh
make && python3 docs/demo/render.py ./logtint docs/demo.gif
```

## Ideas for a first change

Issues labelled "good first issue" are small, well-described changes
that are a good way to learn the code. Leave a comment on one before you
start, so two people don't work on the same thing.

## Style

- C99 plus POSIX.1-2008; no other dependencies.
- Tabs for indentation, braces as in the existing code (Linux kernel style).
- The build uses `-Wall -Wextra -Wpedantic -Wconversion` and friends; new code
  should compile without warnings.
- Add a test for every bug fix and new option, and update `README.md`,
  `man/logtint.1` and `--help` when behavior changes.
- Add a line under "Unreleased" in `CHANGELOG.md`.

## Pull requests

- Keep each pull request to one change, and explain why it is needed.
- Write commit messages with a short summary line (under 72 characters),
  a blank line, then the details.
- Contributions are accepted under the MIT License, the same as the project.
