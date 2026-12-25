#!/usr/bin/env bash
# Merge the latest stable KeePassXC into KeePassXL, keeping KeePassXL's changes.
#
#   utils/xl-sync.sh            merge the newest upstream release/* branch
#                               (or develop, if that was the last one merged)
#   utils/xl-sync.sh <ref>      merge a specific upstream branch or tag
#   utils/xl-sync.sh --check    only verify that all KeePassXL hooks are present
#   utils/xl-sync.sh --report   list what is new upstream, to decide what to adopt
#
# Exit codes: 0 merged or already up to date, 1 error, 2 conflicts left to solve.
set -euo pipefail

cd "$(git rev-parse --show-toplevel)"
UPSTREAM_URL=https://github.com/keepassxreboot/keepassxc

# Name and commit of the KeePassXC version merged last. The merge is computed as
# "KeePassXL's changes since that commit, applied to the new version", so files
# KeePassXL never touched can't conflict even when upstream's branches diverge.
STATE=utils/xl-upstream
read -r last_name last < "$STATE"

# Upstream files KeePassXL replaces or doesn't ship. Upstream's changes to them are ignored.
OURS=(
    README.md
    share/icons/application/256x256/apps/keepassxc.png
    share/icons/application/scalable/apps/keepassxc.svg
    share/icons/application/scalable/apps/keepassxc-{locked,unlocked}.svg
    share/icons/application/scalable/apps/keepassxc-monochrome-{dark,light}{,-locked}.svg
    share/icons/application/scalable/mimetypes/application-x-keepassxc.svg
    share/windows/keepassxc{,-kdbx}.ico
)
REMOVED=(.tx/config CODE-OF-CONDUCT.md SECURITY.md codecov.yaml sonar-project.properties)

# file:expected number of KPXL-HOOK marks
HOOKS=(
    CMakeLists.txt:6
    share/CMakeLists.txt:2
    share/translations/CMakeLists.txt:1
    src/CMakeLists.txt:6
    src/browser/BrowserAction.cpp:3
    src/browser/BrowserAction.h:1
    src/browser/BrowserHost.cpp:5
    src/browser/BrowserHost.h:3
    src/browser/BrowserMessageBuilder.cpp:3
    src/browser/BrowserSettingsWidget.cpp:3
    src/browser/BrowserShared.cpp:2
    src/browser/CMakeLists.txt:1
    src/browser/NativeMessageInstaller.cpp:4
    src/browser/NativeMessageInstaller.h:1
    src/cli/CMakeLists.txt:2
    src/cli/Command.cpp:2
    src/cli/DatabaseCreate.cpp:2
    src/cli/keepassxc-cli.cpp:3
    src/core/Config.cpp:5
    src/core/Config.h:1
    src/core/Database.cpp:7
    src/core/EntryAttachments.cpp:1
    src/core/EntryAttachments.h:3
    src/core/EntryAttributes.h:2
    src/core/Tools.cpp:2
    src/core/Totp.h:2
    src/core/Translator.cpp:3
    src/format/Kdbx3Reader.cpp:2
    src/format/Kdbx3Writer.cpp:2
    src/format/Kdbx4Reader.cpp:3
    src/format/Kdbx4Writer.cpp:3
    src/gui/AboutDialog.cpp:6
    src/gui/Application.cpp:6
    src/gui/CategoryListWidget.cpp:2
    src/gui/DatabaseTabWidget.cpp:3
    src/gui/Font.cpp:2
    src/gui/Icons.cpp:2
    src/gui/MainWindow.cpp:4
    src/gui/PasswordGeneratorWidget.cpp:6
    src/gui/PasswordGeneratorWidget.h:2
    src/gui/TotpSetupDialog.cpp:1
    src/gui/UpdateCheckDialog.cpp:1
    src/gui/WelcomeWidget.cpp:1
    src/gui/dbsettings/DatabaseSettingsWidgetDatabaseKey.cpp:3
    src/gui/dbsettings/DatabaseSettingsWidgetEncryption.cpp:3
    src/gui/entry/EntryAttachmentsModel.cpp:1
    src/gui/entry/EntryView.cpp:3
    src/gui/osutils/nixutils/NixUtils.cpp:1
    src/gui/reports/ReportsDialog.cpp:6
    src/gui/styles/base/BaseStyle.cpp:14
    src/keys/CompositeKey.cpp:4
    src/keys/FileKey.cpp:6
    src/keys/FileKey.h:2
    src/keys/PasswordKey.cpp:4
    src/keys/PasswordKey.h:2
    src/main.cpp:6
    src/networking/UpdateChecker.cpp:5
    src/proxy/CMakeLists.txt:1
    src/quickunlock/WindowsHello.cpp:1
    tests/CMakeLists.txt:1
    tests/TestCli.cpp:2
    tests/TestDatabase.cpp:1
    tests/gui/TestGui.cpp:1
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

report() {
    local target=$1 name=$2 log security features fixes extra
    # What was already picked has another id here, but the same title
    missing() { grep -vxFf <(git log --format=%s "$base..HEAD") <<<"$1" || true; }
    list() { git log --no-merges --format='%h %s' "$1" | while read -r id title; do [[ -z "$(missing "$title")" ]] || echo "$id $title"; done; }
    local base; base=$(git merge-base HEAD "$target")
    log=$(list "$last..$target")
    pick() { grep -iE "$1" <<<"$log" | grep -ivE "${2:-^$}" | sed "s#^\([0-9a-f]*\) \(.*\)#- \2 ([\1]($UPSTREAM_URL/commit/\1))#" || true; }
    local words='security|overflow|out-of-bounds|use-after-free|integer wrap|vulnerab|CVE-|injection|leak|sanitiz|bound |dangling|null pointer'
    local other='translation|transifex|\bdocs?\b|documentation|changelog|\bCI\b|workflow|release-tool|typo|bump'
    security=$(pick "$words" "$other")
    fixes=$(pick '^[0-9a-f]+ (fix|correct|prevent|avoid|handle|resolve)' "$words|$other")
    features=$(pick '^[0-9a-f]+ ' "$words|$other|^[0-9a-f]+ (fix|correct|prevent|avoid|handle|resolve)")
    echo "## KeePassXC $name: $(git rev-list --no-merges --count "$last..$target") commits since the last sync"
    printf '\n### Security: adopt\n%s\n' "${security:-None}"
    printf '\n### Fixes: usually worth it\n%s\n' "${fixes:-None}"
    printf '\n### New features and other changes: your choice\n%s\n' "${features:-None}"
    extra=$(list "$target..refs/remotes/upstream/develop" | grep -iE "$words" | grep -ivE "$other" \
        | sed "s#^\([0-9a-f]*\) \(.*\)#- \2 ([\1]($UPSTREAM_URL/commit/\1))#" || true)
    printf '\n### Security, only in the development branch: consider `git cherry-pick -x`\n%s\n' "${extra:-None}"
}

if [[ "${1:-}" == --report ]]; then
    report_only=1
    shift
fi

if [[ -z "${report_only:-}" && -n "$(git status --porcelain --untracked-files=no)" ]]; then
    echo "Commit or stash your changes first." >&2
    exit 1
fi

# Tags are fetched into their own namespace so they never mix with KeePassXL's.
git fetch -q --no-tags "$UPSTREAM_URL" '+refs/heads/*:refs/remotes/upstream/*' '+refs/tags/*:refs/upstream-tags/*'

wanted=${1:-}
if [[ -z "$wanted" && "$last_name" == develop ]]; then
    wanted=develop
fi
if [[ -n "$wanted" ]]; then
    ref=refs/remotes/upstream/$wanted
    git rev-parse -q --verify "$ref^{commit}" >/dev/null || ref=refs/upstream-tags/$wanted
else
    ref=$(git for-each-ref --format='%(refname)' --sort=-version:refname 'refs/remotes/upstream/release/*' | head -n1)
fi
target=$(git rev-parse -q --verify "$ref^{commit}") || { echo "Upstream ref not found: ${wanted:-release/*}" >&2; exit 1; }
name="${ref#refs/remotes/upstream/}"
name="${name#refs/upstream-tags/}"

if [[ -n "${report_only:-}" ]]; then
    report "$target" "$name"
    exit
fi

if git merge-base --is-ancestor "$target" HEAD; then
    echo "Already up to date with KeePassXC $name."
    exit 0
fi

# "-s ours" only records the merge; merge-recursive then does it from the right base.
git merge -q -s ours --no-ff --no-commit "$target"
git merge-recursive "$last" -- HEAD "$target" || true
echo "$name $target" > "$STATE"
git add -- "$STATE"
echo "Merge KeePassXC $name ($(git rev-parse --short "$target"))" > "$(git rev-parse --git-path MERGE_MSG)"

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

git commit -q --no-edit
echo "Merged KeePassXC $name. Build and run the tests before pushing."
