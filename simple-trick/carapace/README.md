# Carapace Scavenger

The door between your computer and Claude. Kept apart from Mask (Mask is the map and the saves).

```
carapace task [show]              show Claude's task, and run it only if you type y
carapace report [FILE] | setup    send a report to your reports repo (setup: your GitHub token, once)
carapace-update                   get the newest Golem (a separate script)
```

## Tasks and reports

Claude writes a task (the exact commands) into your private repo, `golem-reports`, as `task/next.sh`.
`doas carapace task` downloads it, **shows it to you whole**, and runs it only if you type `y`
(`-y` never skips this). Its fingerprint is checked, so a task changed after you read it never runs.
What it printed goes back as a report (`reports/DATE_HOST.txt`), with `mask list` if Mask is there.
Nothing ever runs on its own.

`doas carapace report setup` keeps your GitHub token once, in `/etc/carapace/github-token` (root only).
It's handed to curl through a file, never on the command line. The repo is `reports` in `/etc/carapace.conf`.

## Update

`carapace-update` asks GitHub for the newest Golem release, downloads the ISO, and checks the checksum GitHub
gives for it (a mismatch is thrown away). Only after your `y` is it kept, in `/root/golem-updates`.
Then you write it to your USB stick. Nothing on the computer changes on its own.

## Build, install, test

```
make                  # needs a C compiler and curl
doas make install     # carapace and carapace-update to /usr/local/bin, carapace.conf to /etc
make test             # task, report and update against a pretend GitHub on this computer
```

## Files

```
src/main.c        finds the command
src/task.c        carapace task
src/report.c      carapace report
src/github.c      the door to your reports repo (curl, the token, base64)
src/settings.c    /etc/carapace.conf
src/say.c         talking to you
src/run.c         running other programs
scripts/carapace-update   carapace-update
tests/test.sh     the tests (tests/fake-github.py is the pretend GitHub)
```
