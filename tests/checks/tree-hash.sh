#!/bin/bash
# Hash contract regression: compare the production batch path and portable fallback
# against an independent per-file definition on an isolated Git working tree.
set -eu
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P)
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-treehash.XXXXXX")
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/repo/scripts"
cp "$ROOT/scripts/tree-hash.sh" "$T/repo/scripts/tree-hash.sh"
sed 's/\[ -x \/sbin\/sha256sum \]/[ 1 = 0 ]/g' "$ROOT/scripts/tree-hash.sh" > "$T/repo/scripts/fallback.sh"
cd "$T/repo"
git init -q
printf 'build/\n' > .gitignore
mkdir build
printf 'hello\000world\n' > 'space name'
printf 'tab\n' > $'tab\tname'
printf 'slash\n' > 'back\slash'
printf 'dash\n' > ./-leading
printf 'unicode\n' > '日本語'
: > empty
printf '#!/bin/sh\nexit 0\n' > executable
chmod +x executable
ln -s 'space name' link
ln -s missing dangling
# All commands run against this fixture; no project index or user configuration is modified.
git add .
git -c user.name=fixture -c user.email=fixture@example.invalid -c commit.gpgsign=false commit -qm fixture

reference() {
  local f mode sum dirty=clean
  : > "$T/lines"
  while IFS= read -r -d '' f; do
    if [ -L "$f" ]; then
      mode=120000
      # Independent oracle: hash exact Git symlink blob bytes without calling readlink.
      oid=$(git ls-files -s -- "$f" | awk 'NR == 1 { print $2 }')
      sum=$(git cat-file blob "$oid" | shasum -a 256 | cut -d' ' -f1)
    elif [ -f "$f" ]; then
      if [ -x "$f" ]; then mode=100755; else mode=100644; fi
      sum=$(shasum -a 256 < "$f" | cut -d' ' -f1)
    else dirty=dirty; continue
    fi
    printf '%s %s %s\n' "$mode" "$f" "$sum" >> "$T/lines"
  done < <(git ls-files -z -c -o --exclude-standard)
  [ -z "$(git status --porcelain)" ] || dirty=dirty
  printf '%s worktree=%s\n' "$(sort "$T/lines" | shasum -a 256 | cut -d' ' -f1)" "$dirty"
}
compare() {
  reference > "$T/reference"
  /bin/bash scripts/tree-hash.sh > "$T/batch"
  /bin/bash scripts/fallback.sh > "$T/fallback"
  cmp "$T/reference" "$T/batch"
  cmp "$T/reference" "$T/fallback"
  echo "CASE tree-hash.$1 ok"
}
compare clean
printf 'changed\n' >> 'space name'
printf 'untracked\n' > untracked
chmod -x executable
rm empty
compare dirty-deleted-mode
printf 'ignored\n' > build/ignored
compare ignored
ln -s missing newline-target
git add newline-target
git -c user.name=fixture -c user.email=fixture@example.invalid -c commit.gpgsign=false commit -qm symlink-target-no-newline
compare symlink-target-no-newline
hash_without_newline=$(/bin/bash scripts/tree-hash.sh | awk '{print $1}')
ln -sfn $'missing\n' newline-target
git add newline-target
git -c user.name=fixture -c user.email=fixture@example.invalid -c commit.gpgsign=false commit -qm symlink-target-one-newline
compare symlink-target-one-newline
hash_with_newline=$(/bin/bash scripts/tree-hash.sh | awk '{print $1}')
[ "$hash_without_newline" != "$hash_with_newline" ] || { echo 'tree-hash collapsed a trailing symlink newline' >&2; exit 1; }
ln -sfn $'missing\n\n' newline-target
git add newline-target
git -c user.name=fixture -c user.email=fixture@example.invalid -c commit.gpgsign=false commit -qm symlink-target-two-newlines
compare symlink-target-two-newlines
hash_with_two_newlines=$(/bin/bash scripts/tree-hash.sh | awk '{print $1}')
[ "$hash_with_newline" != "$hash_with_two_newlines" ] || { echo 'tree-hash collapsed multiple trailing symlink newlines' >&2; exit 1; }
echo 'CASE tree-hash.symlink-trailing-newline ok'
printf 'bad\n' > $'newline\nname'
if /bin/bash scripts/tree-hash.sh > "$T/newline.out" 2> "$T/newline.err"; then
  echo 'tree-hash accepted an unsupported newline path' >&2; exit 1
fi
grep -q 'path contains a newline' "$T/newline.err"
echo 'CASE tree-hash.newline-refused ok'
