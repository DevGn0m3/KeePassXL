#!/usr/bin/env bash
# Merge the latest stable KeePassXC into KeePassXL, keeping KeePassXL's changes.
#
#   utils/xl-sync.sh            merge the newest upstream release/* branch
#   utils/xl-sync.sh <ref>      merge a specific upstream branch or tag
#   utils/xl-sync.sh --check    only verify that all KeePassXL hooks are present
#
# Exit codes: 0 merged or already up to date, 1 error, 2 conflicts left to solve.
set -euo pipefail

cd "$(git rev-parse --show-toplevel)"
UPSTREAM_URL=https://github.com/keepassxreboot/keepassxc

# Upstream files KeePassXL replaces or doesn't ship. Upstream's changes to them are ignored.
OURS=(README.md)
REMOVED=(.tx/config CODE-OF-CONDUCT.md SECURITY.md codecov.yaml sonar-project.properties)

# file:expected number of KPXL-HOOK marks
HOOKS=(
    src/CMakeLists.txt:1
    src/cli/CMakeLists.txt:1
    src/cli/Command.cpp:2
    src/gui/AboutDialog.cpp:2
    src/gui/PasswordGeneratorWidget.cpp:6
    src/gui/PasswordGeneratorWidget.h:2
    tests/CMakeLists.txt:1
    tests/TestCli.cpp:2
)

check_hooks() {
    local status=0 entry file expected found
    for entry in "${HOOKS[@]}"; do
        file=${entry%:*} expected=${entry##*:}
        found=$(grep -c KPXL-HOOK "$file" || true)
        if [[ "$found" != "$expected" ]]; then
            echo "Missing hooks in $file: expected $expected, found ${found:-0}" >&2
            status=1
        fi
    done
    return $status
}

if [[ "${1:-}" == --check ]]; then
    check_hooks && echo "All KeePassXL hooks present."
    exit
fi

if [[ -n "$(git status --porcelain --untracked-files=no)" ]]; then
    echo "Commit or stash your changes first." >&2
    exit 1
fi

# Tags are fetched into their own namespace so they never mix with KeePassXL's.
git fetch --no-tags "$UPSTREAM_URL" '+refs/heads/*:refs/remotes/upstream/*' '+refs/tags/*:refs/upstream-tags/*'

if [[ -n "${1:-}" ]]; then
    ref=refs/remotes/upstream/$1
    git rev-parse -q --verify "$ref^{commit}" >/dev/null || ref=refs/upstream-tags/$1
else
    ref=$(git for-each-ref --format='%(refname)' --sort=-version:refname 'refs/remotes/upstream/release/*' | head -n1)
fi
target=$(git rev-parse -q --verify "$ref^{commit}") || { echo "Upstream ref not found: ${1:-release/*}" >&2; exit 1; }
name="${ref#refs/remotes/upstream/}"
name="${name#refs/upstream-tags/}"

if git merge-base --is-ancestor "$target" HEAD; then
    echo "Already up to date with KeePassXC $name."
    exit 0
fi

git merge --no-ff --no-commit "$target" || true
git rev-parse -q --verify MERGE_HEAD >/dev/null || { echo "The merge could not start." >&2; exit 1; }

for file in "${OURS[@]}"; do
    git checkout -q HEAD -- "$file"
done
for file in "${REMOVED[@]}"; do
    git rm -rfq --ignore-unmatch -- "$file"
done
# KeePassXL doesn't edit translations, so conflicts there always take upstream's version.
while IFS= read -r -d '' file; do
    git checkout -q --theirs -- "$file" && git add -- "$file"
done < <(git diff -z --name-only --diff-filter=U -- share/translations)

conflicts=$(git diff --name-only --diff-filter=U)
if [[ -n "$conflicts" ]]; then
    echo "Conflicts to solve by hand:" >&2
    sed 's/^/  /' <<<"$conflicts" >&2
    echo "Then run: utils/xl-sync.sh --check && git commit   (or git merge --abort)" >&2
    exit 2
fi
if ! check_hooks; then
    echo "The merge was not committed. Restore the hooks, or run git merge --abort." >&2
    exit 2
fi

git commit -q -m "Merge KeePassXC $name ($(git rev-parse --short "$target"))"
echo "Merged KeePassXC $name. Build and run the tests before pushing."
