# Changelog

All notable changes to logtint are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and version numbers
follow [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- `-E` / `--regex` opts into POSIX extended regular expressions for include and exclude filters, with case folding and match highlighting.
- Bash and zsh completions for options, levels, colors and file names.
- `FORCE_COLOR` and `CLICOLOR_FORCE` can enable color through a pipe.
- `-n` selects the last N lines from a pipe when not following.
- Demo GIF at the top of the README, and the script that makes it.

## [0.1.0] - 2026-12-15

### Added

- Print files or standard input with each line colored by its level.
- `-f` to follow files, including truncated and rotated files.
- `-n` to start at the last N lines of a file.
- `-e`, `-x` and `-i` to show or hide lines by keyword, with matches
  highlighted.
- `-l` to show only lines at or above a level; indented continuation lines
  keep the level of their entry.
- `--color=auto|always|never`, `NO_COLOR` and `TERM=dumb` support.
- File name prefixes when reading several inputs, and `-q` to turn them off.
- Man page, unit tests, command-line tests and GitHub Actions CI.
