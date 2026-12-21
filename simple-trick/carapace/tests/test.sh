#!/bin/sh
# test.sh: carapace task and carapace report, against a pretend GitHub on this computer. Changes nothing else.
# How it works: go to the repo's top folder, make a temporary folder T (deleted at the end by the trap),
# start the pretend GitHub, then run carapace many times and check each output contains an expected phrase.
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
passed=0; failed=0
# expect WANT COMMAND...: run COMMAND, catch everything it prints (normal and error output), and
# if WANT appears in it, count a pass; otherwise count a failure and print what was wanted and what came.
expect() {
    want=$1; shift
    out=$("$@" 2>&1)
    if printf '%s' "$out" | grep -qF -- "$want"; then passed=$((passed + 1))
    else failed=$((failed + 1)); printf 'FAILED: %s\n  wanted: %s\n  got: %s\n' "$*" "$want" "$out"; fi
}

# Set up: a pretend repo folder, a token file, start fake-github.py in the background (& means "don't wait").
# Then wait up to about 3 seconds (10 x 0.3s) for it to write its port number.
mkdir -p "$T/repo/task"
printf 'secret-token\n' > "$T/token"
python3 tests/fake-github.py "$T/repo" "$T/port" secret-token &
FAKE=$!
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$T/port" ] && break; sleep 0.3; done
# Write a carapace.conf pointing at the pretend GitHub, and point carapace at test folders through the
# CARAPACE_* variables, so the real /etc and /run are never touched. Then put a task in the pretend repo.
printf 'github = http://127.0.0.1:%s\nreports = me/golem-reports\n' "$(cat "$T/port")" > "$T/carapace.conf"
export CARAPACE_CONF="$T/carapace.conf" CARAPACE_TOKEN="$T/token" CARAPACE_RUN="$T/run"
printf 'echo hello from the task\n' > "$T/repo/task/next.sh"

# The checks, in plain words:
#   show prints the task; "n" doesn't run it; "y" runs it; the report holds the task's output, its exit code
#   and the saves section; -y with "n" still doesn't run (the task asks you itself);
#   a task changed after "show" is refused by "yes"; a plain report is sent; a wrong token gets 401;
#   no token file gets a clear message; an unknown command is named; help lists the commands.
expect "echo hello from the task"     ./carapace task show
expect "Not run."                     sh -c "printf 'n\n' | ./carapace task"
expect "hello from the task"          sh -c "printf 'y\n' | ./carapace task"
expect "hello from the task"          sh -c "cat '$T'/repo/reports/*.txt"
expect "exit code: 0"                 sh -c "cat '$T'/repo/reports/*.txt"
expect "== Saves (mask list)"         sh -c "cat '$T'/repo/reports/*.txt"
expect "Not run."                     sh -c "printf 'n\n' | ./carapace -y task"      # -y never runs a task
expect "changed since you read it"    sh -c "./carapace task show >/dev/null; echo 'echo sneaky' >> '$T/run/task.sh'; ./carapace task yes"
expect "sent: reports/"               ./carapace report
expect "GitHub said 401"              sh -c "printf 'wrong\n' > '$T/token2'; CARAPACE_TOKEN='$T/token2' ./carapace report"
expect "no GitHub token"              env CARAPACE_TOKEN="$T/none" ./carapace task
expect "no command 'fly'"             ./carapace fly
expect "carapace task"                ./carapace help
# Stop the pretend GitHub.
kill $FAKE

# carapace-update tests: a pretend ISO, its real fingerprint, and a pretend release list in a file.
# file:// addresses let curl read local files as if they were downloads.
# Checks: "n" keeps nothing; "y" keeps it under the right name; a wrong checksum is thrown away.
# carapace-update, against a pretend release on this computer.
mkdir -p "$T/rel"; printf 'pretend iso\n' > "$T/rel/golem-scratch.iso"
sum=$(sha256sum "$T/rel/golem-scratch.iso" | cut -d' ' -f1)
printf '{"tag_name":"scratch-9","assets":[{"name":"golem-scratch.iso","digest":"sha256:%s","browser_download_url":"file://%s/rel/golem-scratch.iso"}]}\n' "$sum" "$T" > "$T/latest.json"
export GOLEM_RELEASE="file://$T/latest.json" GOLEM_KEEP="$T/keep"
expect "Not kept."                    sh -c "printf 'n\n' | sh scripts/carapace-update"
expect "kept: $T/keep/golem-scratch-9.iso" sh -c "printf 'y\n' | sh scripts/carapace-update"
printf '{"tag_name":"scratch-9","assets":[{"name":"golem-scratch.iso","digest":"sha256:0000","browser_download_url":"file://%s/rel/golem-scratch.iso"}]}\n' "$T" > "$T/latest.json"
expect "checksum doesn't match"       sh -c "printf 'y\n' | sh scripts/carapace-update"

# Print the totals. The last line decides the result: success only if nothing failed (make test uses this).
echo "$passed passed, $failed failed"
[ "$failed" -eq 0 ]
