#!/bin/sh
# The regression tests of Larus: run from the root of the repository (or by `make test`).
#
#   continuous-integration/run_tests.sh [-j <jobs>] [-l <larus binary>] [pattern]
#
# Each problem is run with each of the engines of its suite (see SUITES below):
#   tests/                   stl, smtbv -i, geo: must be proved
#   tests_function_symbols/  smtufbv, geo:      must be proved
#   tests_unprovable/        stl, smtbv, geo:   must not be proved
# In a git checkout, only the problems tracked by git are run.
# A proved problem is also checked by Rocq (-vrocq) when `rocq` is in the PATH.
# known_failures.txt lists the runs that are expected to fail for now, and the problems that
# are skipped; they are reported but do not make the run fail. A pattern selects the problems
# whose path contains it. The exit status is the number of unexpected results (at most 125).

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
larus=$root/larus
jobs=4
while [ $# -gt 0 ]; do
  case $1 in
    -j) jobs=$2; shift 2 ;;
    -j*) jobs=${1#-j}; shift ;;
    -l) larus=$(cd "$(dirname "$2")" && pwd)/$(basename "$2"); shift 2 ;;
    *) break ;;
  esac
done
pattern=${1:-}
[ -x "$larus" ] || { echo "no Larus binary $larus: run make first"; exit 125; }

# suite | engine options | expected status | time limit of Larus (s)
SUITES="tests|-estl|Theorem|20
tests|-esmtbv -i -p32 -n3|Theorem|40
tests|-egeo|Theorem|20
tests_function_symbols|-esmtufbv -m8 -p40 -n3|Theorem|60
tests_function_symbols|-egeo|Theorem|20
tests_unprovable|-estl|Unknown|10
tests_unprovable|-esmtbv|Unknown|10
tests_unprovable|-egeo|Unknown|10"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# the Rocq tactics, compiled once
rocq=no
if command -v rocq > /dev/null 2>&1; then
  mkdir -p "$work/proofs"
  cp "$root/proofs/general_tactics.v" "$work/proofs/"
  if (cd "$work" && rocq compile -R proofs src -q proofs/general_tactics.v) > /dev/null 2>&1; then
    rocq=yes
  else
    echo "warning: the Rocq tactics do not compile; the proofs are not checked by Rocq"
  fi
fi

# one line per run: suite|engine|expected|limit|file
problems() { # suite: its problems, those tracked by git in a git checkout
  if git -C "$here" rev-parse --is-inside-work-tree > /dev/null 2>&1; then
    git -C "$here" ls-files "$1/*.p" | sed "s|^|$here/|"
  else
    ls "$here/$1"/*.p
  fi
}
echo "$SUITES" | while IFS='|' read -r suite engine expected limit; do
  problems "$suite" | while read -r f; do
    case "$f" in *"$pattern"*) echo "$suite|$engine|$expected|$limit|$f" ;; esac
  done
done > "$work/runs"
total=$(wc -l < "$work/runs" | tr -d ' ')
echo "Larus: $larus; Rocq check: $rocq; $total runs, $jobs at a time"

# one run: prints "<result>|<engine>|<problem>|<details>"
cat > "$work/run1.sh" <<'EOF'
#!/bin/sh
IFS='|' read -r suite engine expected limit f <<LINE
$1
LINE
larus=$2; rocq=$3; work=$4; here=$5
name=${f#"$here"/}
d=$(mktemp -d "$work/run.XXXXXX")
mkdir -p "$d/proofs"
[ "$rocq" = yes ] && cp "$work/proofs/general_tactics.v" "$work/proofs/general_tactics.vo" "$d/proofs/"
v=; [ "$rocq" = yes ] && [ "$expected" = Theorem ] && v=-vrocq
# Larus has its own time limit, but not the check by Rocq: the whole run is limited
out=$(cd "$d" && perl -e 'alarm shift; exec @ARGV' $((limit * 2 + 30)) "$larus" -l"$limit" $engine $v "$f" 2>&1)
status=$(printf '%s\n' "$out" | grep -a 'SZS status' | tail -1 | awk '{print $4}')
status=${status:-none}
detail=$status
if [ "$status" = Theorem ] && [ -n "$v" ]; then
  if printf '%s\n' "$out" | grep -aq RocqCorrect; then detail="$detail, Rocq ok"
  else detail="$detail, Rocq rejects the proof"; status=RocqWrong; fi
fi
[ "$status" = none ] && detail="no status (time limit of the whole run reached, or crash)"
if [ "$status" = "$expected" ]; then r=ok; else r=FAIL; fi
echo "$r|$engine|$name|$detail"
rm -rf "$d"
EOF
chmod +x "$work/run1.sh"

: > "$work/results"
tr '\n' '\0' < "$work/runs" | xargs -0 -P "$jobs" -I{} \
  sh -c '"$0" "$1" "$2" "$3" "$4" "$5" >> "$6"; printf "." >&2' \
  "$work/run1.sh" {} "$larus" "$rocq" "$work" "$here" "$work/results"
echo >&2

# known failures and skipped problems: lines "<engine or *>|<problem>|<reason>"
known=$here/known_failures.txt
is_known() { # engine problem
  grep -v '^#' "$known" 2>/dev/null | awk -F'|' -v e="$1" -v p="$2" \
    '($1 == e || $1 == "*") && $2 == p { print $3; found = 1 } END { exit !found }'
}

ok=0; fail=0; kfail=0; kpass=0
sort -t'|' -k3,3 -k2,2 "$work/results" > "$work/sorted"
while IFS='|' read -r r engine name detail; do
  reason=$(is_known "$engine" "$name")
  if [ "$r" = ok ]; then
    if [ -n "$reason" ]; then
      kpass=$((kpass + 1)); echo "FIXED?  $engine $name: $detail (listed as known: $reason)"
    else ok=$((ok + 1)); fi
  elif [ -n "$reason" ]; then
    kfail=$((kfail + 1)); echo "known   $engine $name: $detail ($reason)"
  else
    fail=$((fail + 1)); echo "FAIL    $engine $name: $detail"
  fi
done < "$work/sorted"

echo
echo "$ok ok, $fail unexpected failures, $kfail known failures, $kpass known failures that passed"
[ $fail -gt 125 ] && fail=125
exit $fail
