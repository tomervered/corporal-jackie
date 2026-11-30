# The Legal & Privacy folder

Since this change, the Windows and macOS packages keep every legal text in one folder, `Legal & Privacy`, so the top of the package holds only what a person runs.

## What is where

Windows package:

| At the top | In `Legal & Privacy` |
| --- | --- |
| `CorporalJackie.exe` (the launcher) | `LICENSE.txt` (GPL-3.0, the app's license) |
| `app\` (the real app, its DLLs, plugins and QML) | `THIRD_PARTY_NOTICES.txt` |
| `Update Corporal Jackie.cmd` | `licenses\` (one subfolder per library) |
| `build.txt`, `manifest.txt`, `manifest.sig` | `SOURCE.txt` (where to get the source) |
| | `PRIVACY.md`, `COPYRIGHT_POLICY.md`, `THIRD_PARTY_CONTENT.md`, `COPYRIGHT_COMPLAINTS.md` |

macOS: `CorporalJackie.app` at the top, and the same `Legal & Privacy` folder beside it.

## Why some files stay at the top

- `build.txt`, `manifest.txt`, `manifest.sig`: the updater (`app\updater\apply-update.ps1`) reads `build.txt` and `manifest.txt` at the top of the install, and every copy already installed has that path built in. Moving them would break updates for those copies.
- `Update Corporal Jackie.cmd`: the person drags an update onto it, and `README-update.txt` tells them to find it in their Corporal Jackie folder. It calls `app\updater\apply-update.ps1` relative to itself.
- `app\`: the launcher starts `app\CorporalJackie.exe`. Qt's DLLs, plugins and `qt.conf` must stay next to that exe.

The Windows Package step in CI fails when anything other than `CorporalJackie.exe`, `app`, `Legal & Privacy` and `Update Corporal Jackie.cmd` appears at the top (the build and manifest files come in the step after).

## Licenses

GPL-3.0 and LGPL require the license texts, notices and an offer of source to go with the program. They do not say where in the package. A clearly named folder in the same download meets that, as long as nothing is left out.

## Updating an older copy

No special step. An update package lists the new paths in its signed manifest, so the updater adds the files in `Legal & Privacy` and removes the old ones at the top (the same way it removes any file a build no longer has). `tests/updater/Test-Updater.ps1` checks this with a file moved into a folder whose name has a space and an `&`.

## How to undo it

The change is five small commits. To undo all of it, revert them, newest first:

```
git revert --no-edit <the "Docs: add commit hashes" commit> 63774be b08a052 897c1cc dc7f717
```

As pushed: dc7f717 Windows, 897c1cc macOS, b08a052 privacy text, 63774be this doc, then one commit that added these hashes. To undo only part of it, revert just that commit (for example only 897c1cc to put the macOS files back at the top).

The commit titles, so they can be found after a squash or rebase:

1. `Windows package: move legal and privacy files into "Legal & Privacy"`
2. `macOS package: same "Legal & Privacy" folder next to the app`
3. `Privacy screens: say PRIVACY.md is in the Legal & Privacy folder`
4. `Docs: describe the Legal & Privacy folder and how to undo it`
5. `Docs: add commit hashes to the Legal & Privacy undo steps`

If the pull request was squash-merged, revert its one merge commit instead.

To undo by hand, without git revert:

1. `packaging/windows/collect-licenses.sh` and `packaging/macos/collect-licenses.sh`: set `LIC="$DIST/licenses"`, write each copied file and `SOURCE.txt` to `$DIST` instead of `$LEGAL`, and drop the `LEGAL=` line and the `cp "$ROOT/LICENSE"` line.
2. `.github/workflows/ci.yml`: put back `cp LICENSE dist/LICENSE.txt` before each `collect-licenses.sh` call (Windows and macOS), remove the "Unexpected at the top of the package" check, and change the update test's two `Legal & Privacy/LICENSE.txt` paths back to `LICENSE.txt`.
3. `tests/updater/Test-Updater.ps1`: in `$v11`, change `'Legal & Privacy\LICENSE.txt'` back to `'LICENSE.txt'` and drop the two checks after "removed file still there".
4. `src/ui/PrivacySettings.qml` and `src/ui/PrivacyScreen.qml`: change "in the Legal & Privacy folder next to the app" back to "next to the app".
5. `README.md`, `docs/DEPENDENCIES.md`, `docs/ENGINE.md`: drop the `Legal & Privacy` mentions, and delete this file.

Copies updated across the undo move the files back to the top the same way.
