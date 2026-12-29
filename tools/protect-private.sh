#!/bin/sh
# Installs a Git hook that refuses any commit holding something from private/ or a portrait, even one added by force.
set -eu
cd "$(dirname "$0")/.."
hook="$(git rev-parse --git-path hooks)/pre-commit"
if [ -e "$hook" ] && ! grep -q 'clanker-private' "$hook"; then echo "There is already a pre-commit hook: $hook" >&2; exit 1; fi
cat > "$hook" <<'H'
#!/bin/sh
# clanker-private: personal data and connections never leave this computer.
if git diff --cached --name-only --diff-filter=ACMR | grep -qE '(^|/)(private/|face-[^/]+-[0-9a-f]{16}$)'; then
  echo "Stopped: private/ must never be committed, nor portraits (face-*). Undo it with: git restore --staged and the name of the file" >&2
  exit 1
fi
H
chmod +x "$hook"
echo "private/ is protected."
