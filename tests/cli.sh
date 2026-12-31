#!/bin/sh
# Command-line tests for logtint. Usage: sh tests/cli.sh ./logtint
# SPDX-License-Identifier: MIT

set -u

# Color tests set these explicitly; a developer or CI may export any of them.
unset NO_COLOR FORCE_COLOR CLICOLOR_FORCE

LOGTINT=${1:-./logtint}
case $LOGTINT in
/*) ;;
*) LOGTINT=$(pwd)/$LOGTINT ;;
esac

TMP=$(mktemp -d "${TMPDIR:-/tmp}/logtint-cli.XXXXXX") || exit 1
FOLLOW_PID=
cleanup() {
	[ -n "$FOLLOW_PID" ] && kill "$FOLLOW_PID" 2>/dev/null
	rm -rf "$TMP"
}
trap cleanup EXIT INT TERM

pass=0
fail=0
ESC=$(printf '\033')

ok() { pass=$((pass + 1)); }
not_ok() {
	fail=$((fail + 1))
	echo "FAIL: $1" >&2
	shift
	for line in "$@"; do echo "  $line" >&2; done
}

# expect NAME EXPECTED_OUTPUT COMMAND...
expect() {
	name=$1
	want=$2
	shift 2
	got=$("$@" 2>"$TMP/stderr")
	if [ "$got" = "$want" ]; then ok; else
		not_ok "$name" "want: $want" "got:  $got" "stderr: $(cat "$TMP/stderr")"
	fi
}

# expect_status NAME STATUS COMMAND...
expect_status() {
	name=$1
	want=$2
	shift 2
	"$@" >/dev/null 2>&1
	got=$?
	if [ "$got" -eq "$want" ]; then ok; else
		not_ok "$name" "want exit $want, got $got"
	fi
}

# wait_for FILE TEXT: wait up to about 5 seconds for TEXT to appear in FILE.
wait_for() {
	i=0
	while [ $i -lt 100 ]; do
		grep -q -- "$2" "$1" 2>/dev/null && return 0
		sleep 0.05
		i=$((i + 1))
	done
	return 1
}

# Completion scripts are optional: exercise them when the shell is available.
compdir=$(dirname "$0")/../completions
if command -v bash >/dev/null 2>&1; then
	complete_words() {
		bash --noprofile --norc -c '
			source "$1" || exit; shift
			COMP_WORDS=(logtint "$@")
			COMP_CWORD=$((${#COMP_WORDS[@]} - 1))
			# compopt only has a Readline context during interactive completion.
			compopt() { :; }
			_logtint
			printf "%s\n" "${COMPREPLY[@]}"
		' bash "$compdir/logtint.bash" "$@"
	}
	expect "complete a long option" "--level" complete_words --le
	expect "complete the regex option" "--regex" complete_words --re
	expect "complete the short regex option" "-E" complete_words -E
	expect "complete a level" "warn" complete_words -l wa
	expect "complete split color value" "never" complete_words --color = ne
	expect "complete unsplit color value" "--color=always" complete_words --color=alw
	expect "no color values for a separate word" "" complete_words --color ne
	expect "complete another option after bare --color" "--level" complete_words --color --le
	expect "do not complete options after --" "" complete_words -- --le
fi
if command -v zsh >/dev/null 2>&1; then
	expect_status "zsh completion syntax" 0 zsh -fn "$compdir/_logtint"
fi

cd "$TMP" || exit 1

cat > app.log <<'LOG'
2026-12-15 09:00:00 INFO server started
2026-12-15 09:00:01 DEBUG loading config
2026-12-15 09:00:02 WARN cache is cold
2026-12-15 09:00:03 ERROR database timeout
    at db_connect (db.c:42)
    at main (main.c:10)
2026-12-15 09:00:04 INFO healthcheck ok
plain line without a level
LOG

# --- plain output -------------------------------------------------------
expect "no color when output is not a terminal" "$(cat app.log)" \
	"$LOGTINT" app.log
expect "--color=never" "$(cat app.log)" "$LOGTINT" --color=never app.log
expect "reads standard input" "$(cat app.log)" sh -c "\"$LOGTINT\" < app.log"
expect "reads - as standard input" "$(cat app.log)" sh -c "cat app.log | \"$LOGTINT\" -"

# --- color --------------------------------------------------------------
printf 'ERROR boom\n' > one.log
expect "--color=always colors by level" "${ESC}[31mERROR boom${ESC}[0m" \
	"$LOGTINT" --color=always one.log
expect "--color alone means always" "${ESC}[31mERROR boom${ESC}[0m" \
	"$LOGTINT" --color one.log
expect "NO_COLOR does not override --color=always" "${ESC}[31mERROR boom${ESC}[0m" \
	env NO_COLOR=1 "$LOGTINT" --color=always one.log
red_error="${ESC}[31mERROR boom${ESC}[0m"
expect "FORCE_COLOR enables colors in a pipe" "$red_error" \
	env FORCE_COLOR=1 "$LOGTINT" one.log
expect "even FORCE_COLOR=0 is non-empty" "$red_error" \
	env FORCE_COLOR=0 "$LOGTINT" --color=auto one.log
expect "CLICOLOR_FORCE enables colors with TERM=dumb" "$red_error" \
	env CLICOLOR_FORCE=1 TERM=dumb "$LOGTINT" one.log
expect "empty color variables do not force a pipe" "ERROR boom" \
	env FORCE_COLOR= CLICOLOR_FORCE= "$LOGTINT" one.log
expect "CLICOLOR_FORCE=0 does not force a pipe" "ERROR boom" \
	env CLICOLOR_FORCE=0 "$LOGTINT" one.log
expect "CLICOLOR_FORCE=0 does not cancel FORCE_COLOR" "$red_error" \
	env CLICOLOR_FORCE=0 FORCE_COLOR=1 "$LOGTINT" one.log
expect "NO_COLOR wins over both force variables" "ERROR boom" \
	env NO_COLOR=1 FORCE_COLOR=1 CLICOLOR_FORCE=1 "$LOGTINT" one.log
expect "empty NO_COLOR does not disable forced color" "$red_error" \
	env NO_COLOR= FORCE_COLOR=1 "$LOGTINT" one.log
expect "--color=never wins over both force variables" "ERROR boom" \
	env FORCE_COLOR=1 CLICOLOR_FORCE=1 "$LOGTINT" --color=never one.log
expect "keyword is highlighted" "${ESC}[31mERROR ${ESC}[7mboom${ESC}[27m${ESC}[0m" \
	"$LOGTINT" --color=always -e boom one.log

# --- filters ------------------------------------------------------------
expect "-e keeps matching lines" \
"2026-12-15 09:00:03 ERROR database timeout
2026-12-15 09:00:04 INFO healthcheck ok" \
	"$LOGTINT" -e database -e healthcheck app.log
expect "-x hides matching lines" "$(grep -v ' at ' app.log)" \
	"$LOGTINT" -x " at " app.log
expect "-i ignores case" "2026-12-15 09:00:02 WARN cache is cold" \
	"$LOGTINT" -i -e CACHE app.log
expect "match is case-sensitive by default" "" "$LOGTINT" -e CACHE app.log
expect "-l warn keeps warnings, errors and their stack trace" \
"2026-12-15 09:00:02 WARN cache is cold
2026-12-15 09:00:03 ERROR database timeout
    at db_connect (db.c:42)
    at main (main.c:10)" \
	"$LOGTINT" -l warn app.log
expect "-l error" "$(sed -n '4,6p' app.log)" "$LOGTINT" --level=ERROR app.log

# --- regular expressions ------------------------------------------------
printf 'timeout\nrefused\nTIMEOUT\nuser=123 user=4\nuser=abc\nfoo foo\ntimeout|refused\n' > regex.log
expect "-e remains a literal without -E" 'timeout|refused' \
	"$LOGTINT" -e 'timeout|refused' regex.log
expect_status "valid regex exits 0" 0 "$LOGTINT" -E -e 'timeout|refused' regex.log
expect "-E selects ERE alternations" 'timeout
refused
timeout|refused' "$LOGTINT" -e 'timeout|refused' -E regex.log
expect "--regex and -i apply regardless of option order" 'timeout
TIMEOUT
timeout|refused' "$LOGTINT" -e 'timeout' --regex -i regex.log
expect "regex excludes win over regex includes" 'timeout' \
	"$LOGTINT" -E -e 'timeout|refused' -x 'refus.*' regex.log
expect "exclude-only regex keeps the rest" "$(grep -v '^user=' regex.log)" \
	"$LOGTINT" -E -x '^user=' regex.log
expect "regex matches numbers, not literal metacharacters" 'user=123 user=4' \
	"$LOGTINT" -E -e 'user=[0-9]+' regex.log
expect "regex highlights the longest match at each offset" \
	"${ESC}[7muser=123${ESC}[27m ${ESC}[7muser=4${ESC}[27m${ESC}[0m" \
	"$LOGTINT" -E --color=always -e 'user' -e 'user=[0-9]+' -x 'abc' regex.log
expect "ignore-case applies to exclude regex too" '' \
	"$LOGTINT" -E -i -e 'timeout' -x '^timeout' regex.log
printf 'TIMEOUT\n' > upper.log
expect "case-insensitive regex highlights original text" \
	"${ESC}[7mTIMEOUT${ESC}[27m${ESC}[0m" \
	"$LOGTINT" -E -i --color=always -e 'timeout' upper.log
expect "anchored regex does not match each remaining suffix" \
	"${ESC}[7mfoo${ESC}[27m foo${ESC}[0m" \
	"$LOGTINT" -E --color=always -e '^foo' regex.log
printf 'x word word\n' > zero.log
expect "zero-length match keeps line but highlights no empty range" \
	"x word word${ESC}[0m" "$LOGTINT" -E --color=always -e '^' zero.log
expect "empty match does not hide later nonempty matches" \
	"x ${ESC}[7mword${ESC}[27m ${ESC}[7mword${ESC}[27m${ESC}[0m" \
	"$LOGTINT" -E --color=always -e 'z*|word' zero.log
printf 'foo\nbar\r\nlast' > regex-boundaries.log
expect "regex anchors respect line boundaries and CRLF" 'bar' \
	"$LOGTINT" -E -e '^bar$' regex-boundaries.log
expect "regex anchors respect unterminated last line" 'last' \
	"$LOGTINT" -E -e 'last$' regex-boundaries.log
printf 'first\n\nlast\n' | "$LOGTINT" -E -e '^$' > actual
printf '\n' > expected
if cmp -s actual expected; then ok; else not_ok "regex matches blank line"; fi
# Exactly fills one 64 KiB read chunk, including no trailing newline.
awk 'BEGIN {for (i=0;i<65533;i++) printf "a"; printf "end"}' > regex-long.log
"$LOGTINT" -E -e 'end$' regex-long.log > actual
cat regex-long.log > expected
printf '\n' >> expected
if cmp -s actual expected; then ok; else not_ok "regex on a full unterminated input buffer"; fi
expect_status "invalid regex exits 2" 2 "$LOGTINT" -E -e '(' regex.log
expect_status "invalid exclude regex exits 2" 2 "$LOGTINT" -e timeout -E -x '(' regex.log
"$LOGTINT" -E -e 'valid' -x 'valid' -x '(' missing.log > actual 2> "$TMP/stderr"
status=$?
if [ "$status" -eq 2 ] && [ ! -s actual ] &&
	grep -q "regular expression" "$TMP/stderr" &&
	! grep -q 'missing.log' "$TMP/stderr"; then ok; else
	not_ok "invalid regex is reported before input is opened" "$(cat "$TMP/stderr")"
fi

# --- lines --------------------------------------------------------------
expect "-n 2" "$(tail -n 2 app.log)" "$LOGTINT" -n 2 app.log
expect "-n 0" "" "$LOGTINT" -n 0 app.log
expect "-n larger than the file" "$(cat app.log)" "$LOGTINT" -n 100 app.log
# A real pipe (not a regular file redirected to stdin) cannot seek.
pipe_app() { cat app.log | "$LOGTINT" "$@"; }
expect "-n 2 selects the last two piped lines" "$(tail -n 2 app.log)" pipe_app -n 2
expect "-n 0 on a pipe" "" pipe_app -n 0
expect "-n larger than piped input" "$(cat app.log)" pipe_app -n 100
expect "apply filters after selecting the tail" "" pipe_app -n 2 -l error
expect "retain levels of selected continuation lines" "$(sed -n '4,6p' app.log)" \
	pipe_app -n 5 -l error
printf 'first\nlast without newline' > partial.log
expect "prints a last line without a newline" "first
last without newline" "$LOGTINT" partial.log
pipe_partial() { cat partial.log | "$LOGTINT" "$@"; }
expect "count an unterminated piped line" "last without newline" pipe_partial -n 1
# Verify blank lines byte-for-byte (command substitution strips final newlines).
printf 'discard\nkeep\n\n' | "$LOGTINT" -n 2 > actual
printf 'keep\n\n' > expected
if cmp -s expected actual; then ok; else not_ok "trailing blank line"; fi
# More than one read of input: a retained line can cross a block boundary.
awk 'BEGIN { for (i=1; i<=20000; i++) print "old"; for (i=1; i<=80000; i++) printf "a"; print ""; print "last" }' > long.log
cat long.log | "$LOGTINT" -n 2 > actual
tail -n 2 long.log > expected
if cmp -s expected actual; then ok; else not_ok "multi-block piped tail"; fi
printf 'ERROR crlf\r\nINFO ok\r\n' > crlf.log
expect "strips carriage returns" "${ESC}[31mERROR crlf${ESC}[0m
${ESC}[32mINFO ok${ESC}[0m" "$LOGTINT" --color=always crlf.log

# --- several files ------------------------------------------------------
printf 'INFO b1\n' > b.log
expect "prefixes lines with the file name" "one.log: ERROR boom
b.log: INFO b1" "$LOGTINT" one.log b.log
expect "-q drops the prefix" "ERROR boom
INFO b1" "$LOGTINT" -q one.log b.log

# --- errors -------------------------------------------------------------
expect_status "missing file exits 1" 1 "$LOGTINT" missing.log
expect "missing file does not stop the others" "b.log: INFO b1" \
	"$LOGTINT" missing.log b.log
expect_status "unknown level exits 2" 2 "$LOGTINT" -l loud app.log
expect_status "bad -n exits 2" 2 "$LOGTINT" -n -3 app.log
expect_status "bad --color exits 2" 2 "$LOGTINT" --color=sometimes app.log
expect_status "empty -e exits 2" 2 "$LOGTINT" -e "" app.log
expect_status "unknown option exits 2" 2 "$LOGTINT" --bogus app.log
expect_status "--help exits 0" 0 "$LOGTINT" --help
expect "--version" "logtint 0.1.0" "$LOGTINT" --version

# --- follow -------------------------------------------------------------
printf 'INFO old 1\nINFO old 2\nINFO old 3\n' > live.log
"$LOGTINT" -f -n 1 -s 0.05 live.log > follow.out 2> follow.err &
FOLLOW_PID=$!

if wait_for follow.out "old 3"; then ok; else not_ok "follow prints the last line"; fi
if grep -q "old 2" follow.out; then not_ok "follow -n 1 printed too much"; else ok; fi

printf 'WARN new line\n' >> live.log
if wait_for follow.out "new line"; then ok; else not_ok "follow prints appended lines"; fi

printf 'ERROR half' >> live.log
sleep 0.3
if grep -q "half" follow.out; then not_ok "follow printed half a line"; else ok; fi
printf ' done\n' >> live.log
if wait_for follow.out "ERROR half done"; then ok; else not_ok "follow joins a line written in two parts"; fi

: > live.log
printf 'INFO after truncate\n' >> live.log
if wait_for follow.out "after truncate"; then ok; else
	not_ok "follow notices truncation" "$(cat follow.err)"
fi
if wait_for follow.err "truncated"; then ok; else not_ok "truncation is reported"; fi

mv live.log live.log.1
printf 'INFO last words of old file\n' >> live.log.1
printf 'INFO in the new file\n' > live.log
if wait_for follow.out "in the new file"; then ok; else
	not_ok "follow notices rotation" "$(cat follow.err)"
fi
if grep -q "last words of old file" follow.out; then ok; else
	not_ok "follow finishes the old file before switching"
fi
if wait_for follow.err "replaced"; then ok; else not_ok "rotation is reported"; fi

kill "$FOLLOW_PID" 2>/dev/null
wait "$FOLLOW_PID" 2>/dev/null
FOLLOW_PID=

expect "follow does not queue the tail of a pipe" "$(cat app.log)" pipe_app -f -n 1
# Following a pipe stops when the pipe closes.
expect "follow ends with its pipe" "INFO piped" \
	sh -c "printf 'INFO piped\n' | \"$LOGTINT\" -f -s 0.05"

echo "cli: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
