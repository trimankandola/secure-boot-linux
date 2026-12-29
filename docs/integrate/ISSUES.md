# Integration problems and fixes

## 1. Nobody else could have built this project
- **What happened:** the main README did not say how to build it. The layer versions and the settings were only on one PC, and the steps for the key were marked "not verified".
- **Cause:** the build folder grew lab by lab, and only the changes of each lab were written down.
- **Fix:** settings in the layer, a setup script with fixed versions, a key script, and `docs/BUILD.md`.
- **Evidence:** `logs/01a-setup.log`, `logs/01b-same-settings.log`, and the proof in `logs/05a` to `logs/06`

## 2. A new build folder could reuse only half of the finished parts
- **What happened:** a dry run in the new folder found 1384 of 2758 finished parts, although both folders share the cache and have the same settings. The dry run was stopped before its end; no log was saved.
- **Cause:** BitBake's hash equivalence database. It knows which differently named parts are the same, and it belongs to one build folder: 5.2 MB in the old one, 57 KB in the new one.
- **Fix:** the database (`build/cache/hashserv.db`) was copied into the new folder before the build. Then 2724 of 2758 parts could be reused. Somebody who starts from zero has no cache and builds everything once anyway.
- **Evidence:** `logs/05b-fresh-build.log`

## 3. The first version of the demo script could have deleted the wrong files
- **What happened:** a safety check stopped it before it was ever run. It cleaned up with `rm -f "$logs"/[1-6]-*`.
- **Cause:** if the variable is empty, this points to the root folder of the system.
- **Fix:** nothing is deleted any more. Every run gets a new log folder.
- **Evidence:** `scripts/demo.sh` has no `rm`. The blocked version was not saved.

## 4. The demo reported a failure that did not happen
- **What happened:** 29 of 30 checks passed in the first run. "Slot A gets three tries" failed, but the line was in the log.
- **Cause:** `tail ... | grep -m1` with `pipefail`. `grep` stops at the first match, `tail` is cut off (exit code 141), and the script took that for "not found". It depends on how much text comes after the match, so only the longest log was affected.
- **Fix:** `grep` reads to the end, and the script looks at the text it found, not at the exit code. On the same log the old search failed 200 of 200 times, the new one never. A first try to confirm this gave the opposite result, because `grep` is another program in the interactive shell than in a script.
- **Evidence:** `logs/02a-demo-first-run.log`, `logs/02b-search-test.log`, `logs/03-demo.log`

## 5. The front page said more than the project does
- **What happened:** the main README described the goal "every boot stage is cryptographically verified from the first loader", listed Docker as a technology, and said that the log of lab 1 has a label for each boot stage.
- **Cause:** written before the labs, as a plan, and never compared with the result. TF-A does not check U-Boot, Docker is used nowhere, and the log of lab 1 holds OP-TEE's own tests.
- **Fix:** a new front page. `scripts/check_claims.py` looks for each of its claims in a log, and checks all links between the pages.
- **Evidence:** `logs/07-claims.log`
