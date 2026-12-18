# Windows releases

Run these commands from the repository root in Git Bash. Use a clean checkout with both FSR submodules, the Windows build tools, Python 3.9 or later and GitHub CLI signed in to the repository on GitHub. The staging script reads the launcher and runtime DLLs from the previous release in `VIBE_RELEASE_DIR`. The default directory is `C:/Users/gillis/dev/vibe_release`.

The preflight check runs the interpreter before starting the build. Set `VIBE_RELEASE_PYTHON` to an executable path to choose a specific installation. Otherwise the script checks Python on PATH and local uv installations. An interpreter with NumPy also enables character atlas compression.

The four-archive release includes the optional MotionBricks download. Run `bash tools/anim/mbricks_weights.sh` if the bundle is missing. A linked worktree can reuse the complete bundle in the main checkout.

## Create and publish

Replace the example version with the intended new version.

```bash
bash tools/release/release.sh 0.21.1 --check
bash tools/release/release.sh 0.21.1 --publish
```

The check validates inputs without building. The publish command builds, runs tests, stages assets, runs cold starts and compares warm captures before and after compression, writes the archives and release notes, tags the tested commit, then pushes the tag to origin. GitHub receives one file at a time. The draft becomes public after the four archives and SHA256SUMS match the local sizes and SHA-256 digests.

Omit `--publish` to stop with local files and an annotated tag. The script does not push branch commits.

## Resume a completed build

```bash
bash tools/release/release.sh 0.21.1 --resume-publish
```

Use the same release directory and local tag. The script checks REVISION against that tag and verifies the local archives. It skips matching uploads and stops on unexpected files or mismatched digests. Check an interrupted upload in the GitHub draft before retrying. Nothing gets overwritten automatically.

To test the upload logic offline, run `python tools/release/test_publish.py`.
