#!/usr/bin/env bash
# End-to-end test: runs the built-in demo program, drives the nested OS shell
# through stdin, saves and reloads state, rejects corrupt state files, and
# checks that SIGINT autosaves. Usage: tests/run_shell_test.sh ./vm
set -euo pipefail

vm="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
cd "$work"

fail() { echo "FAIL: $*" >&2; exit 1; }
expect() { # expect <output> <needle> <description>
    grep -qF -- "$2" <<<"$1" || { printf '%s\n' "$1" >&2; fail "$3: missing '$2'"; }
}

# 1. Demo bytecode program and shell commands.
out="$(printf '%s\n' 'mkdir docs' 'cd docs' 'pwd' 'edit notes' 'hello' 'world' '.' \
    'cp notes copy' 'cat copy' 'ls' 'save mystate.osstate' 'exit' | "$vm")" \
    || fail "demo run exited with an error"
expect "$out" "Register 0: 30" "demo program"
expect "$out" "Register 2: 5" "demo program"
expect "$out" "Register 0: 60" "demo function call"
expect "$out" "/docs/" "pwd"
expect "$out" "Copied notes to copy successfully." "cp"
expect "$out" $'Contents of copy:\nhello\nworld' "cat"
expect "$out" "State saved to mystate.osstate" "save"
expect "$out" "VM terminated." "clean exit"
[ -f mystate.osstate ] || fail "state file not written"

# 2. Reload the saved state.
out="$(printf '%s\n' 'pwd' 'cat notes' 'exit' | "$vm" --reload mystate.osstate)" \
    || fail "reload run exited with an error"
expect "$out" "OS state reloaded from mystate.osstate" "reload"
expect "$out" $'Contents of notes:\nhello\nworld' "reloaded content"

# 3. Corrupt state files must be rejected, not trusted.
printf 'OSSTATE\001\000\000\000\377\377\377\177\000\000\000\000' > huge.osstate
head -c 40 mystate.osstate > short.osstate
for bad in huge.osstate short.osstate; do
    out="$(printf 'ls\nexit\n' | "$vm" --reload "$bad" 2>&1)" \
        || fail "VM crashed on $bad: $out"
    expect "$out" "Failed to load state from $bad" "reject $bad"
    expect "$out" "VM terminated." "survive $bad"
done

# 4. SIGINT while the shell waits for input autosaves and exits.
rm -rf states
mkfifo in.fifo
"$vm" < in.fifo > sigint.out 2>&1 &
pid=$!
exec 3> in.fifo
sleep 1
kill -INT "$pid"
for _ in $(seq 50); do kill -0 "$pid" 2>/dev/null || break; sleep 0.1; done
exec 3>&-
if kill -0 "$pid" 2>/dev/null; then kill -KILL "$pid"; fail "VM did not exit on SIGINT"; fi
wait "$pid" || true
out="$(cat sigint.out)"
expect "$out" "Autosaved state to states/save.osstate" "SIGINT autosave"
[ -f states/save.osstate ] || fail "autosave file missing"

echo "run_shell_test: all checks passed"
