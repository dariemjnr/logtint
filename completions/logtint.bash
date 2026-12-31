# Bash completion for logtint.
# SPDX-License-Identifier: MIT
_logtint()
{
	local cur=${COMP_WORDS[COMP_CWORD]} prev=${COMP_WORDS[COMP_CWORD-1]}
	local levels='trace debug info notice warn error fatal' colors='auto always never'
	local values prefix= word i
	COMPREPLY=()

	for ((i=1; i<COMP_CWORD; i++)); do
		[[ ${COMP_WORDS[i]} == -- ]] && return 0
	done

	# Readline normally splits '=' into a word of its own.
	if [[ $cur == = && ($prev == --color || $prev == --level) ]]; then
		cur=
	elif [[ $prev == = ]] && ((COMP_CWORD >= 2)); then
		prev=${COMP_WORDS[COMP_CWORD-2]}
	elif [[ $cur == --color=* || $cur == --level=* ]]; then
		prev=${cur%%=*}
		prefix=$prev=
		cur=${cur#*=}
	elif [[ $cur == -l?* ]]; then
		prev=-l
		prefix=-l
		cur=${cur#-l}
	elif [[ $prev == --color ]]; then
		# The optional color value requires '='; start a new argument.
		prev=
	fi

	case $prev in
		-l|--level) values=$levels ;;
		--color) values=$colors ;;
		*)
			[[ $cur == -* ]] || return 0
			values='-f --follow -n --lines -e --match -x --exclude -i --ignore-case -E --regex
				-l --level --color= -s --sleep-interval -q --quiet -h --help -V --version'
			;;
	esac
	for word in $values; do
		[[ $word == "$cur"* ]] && COMPREPLY+=("$prefix$word")
	done
	# compopt is unavailable in Bash 3; ordinary filename completion still works.
	if type compopt >/dev/null 2>&1; then
		compopt +o default
		if [[ ${#COMPREPLY[@]} == 1 && ${COMPREPLY[0]} == --color= ]]; then
			compopt -o nospace
		fi
	fi
	return 0
}
complete -o default -F _logtint logtint
