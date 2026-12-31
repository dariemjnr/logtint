# logtint

`logtint` is a small terminal tool that prints and follows log files, colors
each line by its level and filters lines by keyword or level. It is written in
plain C99 with no dependencies beyond a POSIX system.

![logtint following a log, showing only warnings, and highlighting a keyword](docs/demo.gif)

Warnings show in yellow, errors and their stack traces in red, and words you
search for are highlighted.

## Features

- Colors lines by level: fatal, error, warn, notice, info, debug and trace.
- Follows files as they grow (`-f`), and keeps going when a file is truncated
  or rotated.
- Shows only lines with certain words (`-e`), hides lines with others (`-x`),
  and highlights the matched text. Use `-E` for POSIX extended regular expressions.
- Shows only lines at or above a level (`-l warn`). Indented lines such as
  stack trace frames stay with the entry they belong to.
- Reads several files at once, naming each line's file, or reads a pipe.
- Detects terminal colors automatically, with environment overrides for
  piped output or plain text.

## Build and install

You need a C99 compiler and GNU make. logtint builds on Linux and macOS.

```sh
make
make test                         # unit and command-line tests
sudo make install                 # installs to /usr/local
make install PREFIX=$HOME/.local  # or install for yourself only
```

`make install` copies the binary, man page, and Bash and zsh completions. With
bash-completion or zsh's `compinit` enabled, press Tab to complete options,
levels, colors and file names. For a custom prefix, source the installed
`share/bash-completion/completions/logtint` in Bash, or add the installed
`share/zsh/site-functions` directory to `fpath` before running `compinit`.
`make uninstall` removes these files. `DESTDIR` is supported for packaging.

## Usage

```
logtint [OPTION]... [FILE]...
```

With no file, or when the file is `-`, logtint reads standard input.

| Option | What it does |
| --- | --- |
| `-f`, `--follow` | Keep reading as the files grow, like `tail -f` |
| `-n`, `--lines=N` | Start at the last N lines (default: whole file, or 10 with `-f`) |
| `-e`, `--match=WORD` | Show only lines containing WORD; repeat for "any of these" |
| `-x`, `--exclude=WORD` | Hide lines containing WORD; may be repeated |
| `-i`, `--ignore-case` | Match words or regular expressions regardless of case |
| `-E`, `--regex` | Treat all `-e` and `-x` arguments as POSIX extended regular expressions |
| `-l`, `--level=LEVEL` | Show only LEVEL or more severe: trace, debug, info, notice, warn, error, fatal |
| `--color[=WHEN]` | `auto` (default), `always` or `never` |
| `-s`, `--sleep-interval=S` | With `-f`, check files every S seconds (default 0.25) |
| `-q`, `--quiet` | Never put the file name in front of lines |
| `-h`, `--help` | Show help |
| `-V`, `--version` | Show the version |

For non-seekable input such as a pipe, an explicit `-n N` keeps the tail
in memory until end of input, then applies the filters. With `-f`, pipes
stream from the beginning instead of waiting for the input to close.

By default, `-e` and `-x` match literal text. With `-E`, they accept POSIX
extended regular expressions (EREs), compiled once before reading any input.
The same include/exclude and `-i` rules apply. With color on, nonempty
matches of the include expressions are highlighted; expressions that match
an empty string still filter lines but don't highlight zero-width matches.
An invalid expression is reported as a usage error (exit status 2).

In the default `--color=auto` mode, a non-empty [`NO_COLOR`](https://no-color.org/)
turns color off. Otherwise a non-empty `FORCE_COLOR` (even `0`), or a
non-empty `CLICOLOR_FORCE` other than `0`, turns it on, even through a pipe
or with `TERM=dumb`. With no override, color requires a terminal and
`TERM` must not be `dumb`. Explicit `--color=always` and `--color=never`
win over all of these.

### Examples

Follow an application log and see only problems:

```sh
logtint -f -l warn /var/log/app.log
```

Watch two services side by side; each line starts with its file name:

```sh
logtint -f api.log worker.log
```

Color the output of another program, keep timeouts and hide health checks:

```sh
journalctl -f | logtint -e timeout -x healthcheck
```

Use an extended regular expression to highlight several kinds of errors:

```sh
logtint -E -i -e 'timeout|refused|user=[0-9]+' -x '^healthcheck' app.log
```

Page through a colored log:

```sh
FORCE_COLOR=1 logtint app.log | less -R
```

### How levels are found

The level of a line is the first whole word in it, in any case, that names a
level:

| Level | Words | Color |
| --- | --- | --- |
| fatal | FATAL, CRIT, CRITICAL, ALERT, EMERG, PANIC | bold red |
| error | ERROR, ERR | red |
| warn | WARN, WARNING | yellow |
| notice | NOTICE | cyan |
| info | INFO | green |
| debug | DEBUG, DBG | blue |
| trace | TRACE | dim |

So `[WARN]`, `level=warning`, `<error>` and `E: error:` are all recognized,
while `ValueError` and `error_count` are not. A line without a level that
starts with a space or tab takes the level of the line above it.

## Exit status

`0` on success, `1` when a file could not be read, `2` for a usage error.

## Limitations

These are known gaps in version 0.1, and good places to start contributing:

- A file that doesn't exist when logtint starts is skipped rather than waited
  for (like `tail -F --retry`).
- Level words are fixed; there is no config file for custom formats.

## Contributing

Bug reports, ideas and pull requests are welcome. See
[CONTRIBUTING.md](CONTRIBUTING.md) for how to build, test and send changes.
Everyone taking part is expected to follow the
[Code of Conduct](CODE_OF_CONDUCT.md).

## License

logtint is released under the [MIT License](LICENSE).
