#!/bin/sh
# Clean-language gate. The explicit "Prince of Darkness" vocabulary is an
# opt-in setting; everything a user sees without turning it on must be clean.
#
# Explicit words are allowed in exactly one place: the right-hand column of
# the table (and the two room prefixes) in source/ozzy.c, between the start
# of TABLE[] and the "end of explicit strings" marker. This script fails if
# any listed word appears
#   - anywhere else in the repository (code, comments, docs, workflows), or
#   - in the left-hand column of that table (the default wording).
#
# The word list is assembled from fragments so this file passes its own scan.
set -eu
cd "$(dirname "$0")/.."

W="f""uck|sh""it|bol""lock|wa""nk|tw""at|cu""nt|bas""tard|pi""ss|blo""ody|ar""se|tos""spot|plo""nker|fa""g|da""mn|cr""ap|bit""ch|di""ck|co""ck|pr""ick|sl""ut|wh""ore"
PATTERN="(^|[^[:alpha:]])($W)"

fail=0

# 1. Everything tracked except the vocabulary table and vendored code.
#    (dick's picks is an album series the song effects look for.)
files=$(git ls-files --cached --others --exclude-standard 2>/dev/null | grep -vE '^(source/ozzy\.c|source/third_party/)' | grep -vE '\.(png|wav)$' || true)
if [ -z "$files" ]; then
	files=$(find . -type f \( -name '*.c' -o -name '*.h' -o -name '*.md' -o -name '*.yml' -o -name '*.sh' -o -name '*.py' -o -name 'Makefile' \) \
		-not -path './.git/*' -not -path './build*' -not -path './tests/build/*' -not -path './source/third_party/*' -not -name 'ozzy.c')
fi
# shellcheck disable=SC2086
hits=$(grep -nEi "$PATTERN" $files 2>/dev/null | grep -viE "dick's picks" || true)
if [ -n "$hits" ]; then
	echo "explicit language outside source/ozzy.c:" >&2
	echo "$hits" >&2
	fail=1
fi

# 2. In ozzy.c: nothing explicit outside the marked block...
outside=$(awk '/^static const vox_t TABLE\[\]/{inb=1} /end of explicit strings/{inb=0; next} !inb{print FILENAME":"FNR":"$0}' source/ozzy.c \
	| grep -Ei "$PATTERN" || true)
if [ -n "$outside" ]; then
	echo "explicit language in source/ozzy.c outside the vocabulary block:" >&2
	echo "$outside" >&2
	fail=1
fi

# 3. ...and the left column (default wording) of every table row is clean.
left=$(awk '/^static const vox_t TABLE\[\]/{inb=1; next} /^};/{inb=0} inb' source/ozzy.c \
	| sed -n 's/^[[:space:]]*{ "\(\([^"\\]\|\\.\)*\)",.*/\1/p' | grep -Ei "$PATTERN" || true)
if [ -n "$left" ]; then
	echo "explicit language in a DEFAULT string (left column of the table):" >&2
	echo "$left" >&2
	fail=1
fi

rows=$(awk '/^static const vox_t TABLE\[\]/{inb=1; next} /^};/{inb=0} inb' source/ozzy.c | grep -c '^[[:space:]]*{ "' || true)
if [ "$rows" -lt 50 ]; then
	echo "could not parse the vocabulary table (found $rows rows): fix this script" >&2
	fail=1
fi

[ "$fail" -eq 0 ] && echo "language check passed ($rows table rows, default wording clean)"
exit "$fail"
