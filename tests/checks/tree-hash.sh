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

# --- gitlink resolution: a tracked gitlink hashes its index sha, so one commit hashes
# the same whether the submodule is initialised (owner checkout) or absent
# (`submodules: false`); an untracked nested repository keeps its prior HEAD resolution.
SYNTH=0123456789abcdef0123456789abcdef01234567
gitc() { git -c user.name=fixture -c user.email=fixture@example.invalid -c commit.gpgsign=false "$@"; }

# One isolated fixture: a tracked regular file, the script under test, and (for the
# gitlink cases) an index entry `sub` pinned to the literal $SYNTH. Fixture A leaves
# sub/ empty; fixture B makes sub/ a real nested repository.
fixture_base() {
  local dir="$T/fixtures/$1"
  mkdir -p "$dir/scripts" || exit 2
  cp "$ROOT/scripts/tree-hash.sh" "$dir/scripts/tree-hash.sh" || exit 2
  (
    cd "$dir" || exit 2
    git init -q || exit 2
    printf 'file\n' > file
    git add file scripts/tree-hash.sh || exit 2
    gitc commit -qm base || exit 2
  ) || exit 2
  printf '%s\n' "$dir"
}

fixture_gitlink() {
  local dir
  dir=$(fixture_base "$1") || exit 2
  (
    cd "$dir" || exit 2
    mkdir sub || exit 2
    git update-index --add --cacheinfo "160000,$SYNTH,sub" || exit 2
    gitc commit -qm gitlink || exit 2
  ) || exit 2
  printf '%s\n' "$dir"
}

# Independent oracle: `sub` is the literal $SYNTH (never read from the index), a
# trailing-slash entry is an untracked nested repository resolved from its own HEAD
# (its prior-behaviour definition), and a regular file hashes its working-tree bytes.
# Only the hash field is compared: a nested repository makes worktree= read dirty.
refhash() {
  local dir="$1" f mode sum
  : > "$T/ref-lines"
  while IFS= read -r -d '' f; do
    case "$f" in
      sub)
        printf '160000 sub %s\n' "$SYNTH" >> "$T/ref-lines" ;;
      */)
        printf '160000 %s %s\n' "$f" "$(git -C "$dir/$f" rev-parse HEAD)" >> "$T/ref-lines" ;;
      *)
        if [ -x "$dir/$f" ]; then mode=100755; else mode=100644; fi
        sum=$(shasum -a 256 < "$dir/$f" | cut -d' ' -f1) || exit 2
        printf '%s %s %s\n' "$mode" "$f" "$sum" >> "$T/ref-lines" ;;
    esac
  done < <(cd "$dir" && git ls-files -z -c -o --exclude-standard)
  sort "$T/ref-lines" | shasum -a 256 | cut -d' ' -f1
}

mkdir -p "$T/fixtures"

# (a) An untracked nested repository keeps its prior HEAD resolution, before and after.
untracked_dir=$(fixture_base untracked-nested) || exit 2
(
  cd "$untracked_dir" || exit 2
  mkdir nested || exit 2
  cd nested || exit 2
  git init -q || exit 2
  printf 'inner\n' > inner
  git add inner || exit 2
  gitc commit -qm inner || exit 2
) || exit 2
nested_head=$(git -C "$untracked_dir/nested" rev-parse HEAD) || exit 2
ref=$(refhash "$untracked_dir") || exit 2
grep -qx "160000 nested/ $nested_head" "$T/ref-lines" || { echo 'reference lost the untracked nested repository HEAD' >&2; exit 1; }
got=$(cd "$untracked_dir" && /bin/bash scripts/tree-hash.sh | awk '{print $1}') || exit 1
[ "$got" = "$ref" ] || { echo "tree-hash.untracked-nested-repo: $got != $ref" >&2; exit 1; }
echo 'CASE tree-hash.untracked-nested-repo ok'

# (b) A tracked gitlink in a pristine checkout (sub/ empty) hashes as its index sha.
empty_dir=$(fixture_gitlink gitlink-empty) || exit 2
empty_ref=$(refhash "$empty_dir") || exit 2
empty_hash=$(cd "$empty_dir" && /bin/bash scripts/tree-hash.sh | awk '{print $1}') || exit 1
[ "$empty_hash" = "$empty_ref" ] || { echo "tree-hash.gitlink-empty: $empty_hash != $empty_ref" >&2; exit 1; }
echo 'CASE tree-hash.gitlink-empty ok'

# (c) An initialised submodule (sub/ is a real repository) hashes the same index sha,
# so the owner checkout and a `submodules: false` checkout of one commit agree.
nested_dir=$(fixture_gitlink gitlink-nested) || exit 2
(
  cd "$nested_dir/sub" || exit 2
  git init -q || exit 2
  printf 'inner\n' > inner
  git add inner || exit 2
  gitc commit -qm inner || exit 2
) || exit 2
nested_ref=$(refhash "$nested_dir") || exit 2
nested_hash=$(cd "$nested_dir" && /bin/bash scripts/tree-hash.sh | awk '{print $1}') || exit 1
[ "$nested_hash" = "$nested_ref" ] || { echo "tree-hash.gitlink-nested: $nested_hash != $nested_ref" >&2; exit 1; }
[ "$nested_hash" = "$empty_hash" ] || { echo "tree-hash.gitlink-nested: an initialised submodule changed the hash ($nested_hash != $empty_hash)" >&2; exit 1; }
echo 'CASE tree-hash.gitlink-nested ok'
