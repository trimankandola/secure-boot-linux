# L4b problems and fixes

## 1. No login with both consoles in one log
- **What happened:** to see the order of the messages, both serial ports were sent to one console. Everything was printed, but the login timed out.
- **Cause:** most likely the input. A shared QEMU console sends what is typed to only one of its ports at a time, and here that seems to have been the secure one. Not checked further.
- **Fix:** none needed. That log is only for the order of the messages. The harness option uses a separate file for the secure console, and the login works.
- **Evidence:** `logs/01c-both-consoles-together.log` (timeout), `logs/01a-normal-console.log` (works)

## 2. `tee-supplicant` was installed but never started
- **What happened:** after adding the packages, `tee-supplicant` was not running, and a client program waited forever.
- **Cause:** the package has only a template, `tee-supplicant@.service`, and nothing says for which device to start it.
- **Fix:** `SYSTEMD_SERVICE` names the instance `tee-supplicant@teepriv0.service`. Yocto then packages only that name and not the template, so the first build failed ("installed but not shipped"); the template is now in `FILES` too.
- **Evidence:** `logs/03-supplicant-not-started.log`, `logs/05a-build-template-not-packaged.log`, `logs/06-supplicant-at-boot.log`

## 3. The device did not power off once `tee-supplicant` had run
- **What happened:** systemd printed "Powering off", then nothing for 60 seconds. A reboot goes the same way, so an A/B rollback would hang too.
- **Cause:** this OP-TEE has a software TPM inside. At shutdown the kernel sends it a last request, the TPM wants to save its state through `tee-supplicant`, and systemd has already stopped that. The kernel waits without a time limit. The only change that made the power-off work was disconnecting the TPM first; the kernel's waiting point at shutdown itself was not captured.
- **Fix:** the service runs `release-ftpm` before it stops: it disconnects the TPM while `tee-supplicant` still answers. If `tee-supplicant` crashes, systemd starts it again, and the device still switches off (`logs/10a-helper-crash.log`).
- **Evidence:** `logs/03-supplicant-not-started.log` and `logs/04b-shutdown-helper-stopped-first.log` (hang), `logs/04a-shutdown-tpm-released-first.log` and `logs/06-supplicant-at-boot.log` (work)

## 4. Commands that BusyBox does not have
- **What happened:** two test commands failed on the device: `timeout` does not exist, and `head -1` needs to be `head -n 1`. So log 03 has no "hello world" result, and log 04b has no stack trace.
- **Fix:** the test runs the program in the background and looks at it after 6 seconds (log 04a).
- **Evidence:** `logs/03-supplicant-not-started.log`, `logs/04b-shutdown-helper-stopped-first.log`

## 5. Two tests that did not test what they said
- **What happened:** the first test reported that an application with a changed byte runs normally. The second one refused it, but for the wrong reason.
- **Cause:** BusyBox on the device again. Its `dd` has no `conv=notrunc`, and the error message was hidden, so the file was never changed. Its `head` has no `-c`, so in the next test everything before the changed byte was missing from the file. Both were noticed because the test printed the difference between the files.
- **Fix:** the changed files are made and checked on Ubuntu, and the device gets them on a small disk. It prints their size and the number of different bytes before it uses them.
- **Evidence:** `logs/09b-test-did-not-change-the-file.log`, `logs/09c-test-lost-the-start-of-the-file.log`, `logs/09c-root-changes-the-app.log` (right)

## 6. OPEN: the first connection fails after `tee-supplicant` restarts
- **What happened:** after a crash or a restart of `tee-supplicant`, the first program that connects gets error 0xffff0000. The next one works. During the shutdown after a crash, the software TPM also stopped with an error, but the device still switched off.
- **Cause:** most likely OP-TEE still uses files that the old `tee-supplicant` had open, gets an error, and opens them again for the next request. Not proven.
- **Fix:** none. A program that uses OP-TEE should try a second time.
- **Evidence:** `logs/10a-helper-crash.log`, `logs/10a-helper-crash-secure.log`, `logs/10b-helper-restarted-cleanly.log`
