# Updates

The source is the Releases page of `AntrelL/PitWall-ETS2`. Implementation: `src/app/updater.cpp`.

## How it works

1. The program asks GitHub for the latest release without signing in.
2. If GitHub refuses (for example, the limit of anonymous requests is used up), the request goes through GitHub CLI (`gh`) when it is
   installed and signed in. PitWall does not see or store the token.
3. The version from the tag `vX.Y.Z` is compared with the current one. The button downloads `PitWall-ETS2.exe` to `<data>\update`.
4. SHA-256 of the file is compared with the value GitHub reports. If they differ, the file is deleted.
5. The running exe is renamed to `.old`, the new one takes its place and starts. If this fails, the old one comes back.
6. The new copy waits for the old one to finish (`--wait <pid>`), deletes `.old` and updates the plugin in the game if it was there.

The file is not signed: trust rests on access to the repository. Whoever can create a release can update the program.

## Releasing a version

1. Raise the version in `CMakeLists.txt`, describe the changes in `CHANGELOG.md`.
2. Commit and push.
3. `scripts\release.ps1` builds, checks and creates the release. It refuses to run with uncommitted changes.

A commit without a release is not an update.

## Checking

`scripts\test-update.ps1` builds a copy with version 0.0.1, updates it from GitHub and makes sure the new one has started.
GitHub caches anonymous answers for a minute, so right after a release the script waits until the new version is visible.
