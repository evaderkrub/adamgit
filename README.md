# adamgit

adamgit is a native desktop Git client. Open a working tree, inspect how branches diverged, review a patch, stage individual lines and commit from one docked workspace. The workflow was inspired by [GitSlop by Rising Edge Systems](https://github.com/Rising-Edge-Systems/gitslop). The C++20 implementation uses the [SDL3 and Dear ImGui desktop template](https://github.com/evaderkrub/davecpptemplate).

Download a platform build from [GitHub Releases](https://github.com/evaderkrub/adamgit/releases). adamgit is available under the [MIT License](LICENSE). Bundled libraries, fonts and icons retain their own [license notices](assets/NOTICE.md).

![adamgit showing a repository graph and commit patch](docs/screenshot.png)

## Using the client

- **Open a repository** with Ctrl+O, drop a folder onto the window, choose a recent working tree, or pass an absolute repository path on the command line. The welcome screen also offers Create and Clone. Ctrl+Tab switches open repositories.
- **Explore history** by selecting a commit or branch. Ctrl-click a second commit to compare snapshots. Filter by SHA, message, author, date or path. Load more history at the bottom of the graph. Ctrl+K searches actions, commits and files.
- **Review changes** in the Changes and Patch panels. Stage or unstage a file with its row button. Select an added or removed line in a unified patch to stage the line or its entire hunk. Split view aligns additions and deletions. Right-click a working file for discard, ignore and edit actions.
- **Edit a file** from Files or Patch. The native editor supports syntax highlighting, undo, find and replace. Ctrl+S saves. Blame shows the author, revision and source for each committed line.
- **Manage branches and remotes** through Repository and the toolbar. Create and switch branches, manage tags, set tracking, fetch, pull and push. Local, HTTPS and SSH remotes use the linked Git library. SSH uses an existing agent and trusted host keys.
- **Integrate changes** through History. Merge, rebase, cherry-pick, revert, amend and reset operate on the active repository. Interactive rebase can reorder, reword, squash, fix up or drop a linear series. A conflicting interactive plan leaves the original branch tip in place. The file editor supports per-region conflict resolution. Ordinary rebases can stop, continue and abort.
- **Work with multiple checkouts** through Repository → Worktrees and Submodules. The sidebar opens registered worktrees and initialized submodules as repository tabs. Stashes can be applied, popped or dropped from the sidebar.
- **Sign commits** through Repository → Commit signing. Select an exported binary or ASCII-armored OpenPGP secret key and enter its passphrase for the session. adamgit signs inside the executable and honors the repository’s `commit.gpgsign` setting. The app keeps signing credentials in memory.
- **Use GitHub or GitLab** through Issues & reviews. Choose a remote, load issues or pull/merge requests, read details and create new entries. Public repositories support anonymous reads. The Account section accepts access tokens or device-flow OAuth. Self-hosted services need the corresponding API selection and a registered, device-flow-enabled client ID. Optional encrypted account storage uses a vault password.
- **Open a terminal** with the Terminal toolbar button or Ctrl+`. The shell starts in the active working tree. Commands available inside it depend on that machine’s shell environment.
- **Adjust the workspace** through View. Panels dock and resize. Five themes and 70–200% interface scaling are available. Ctrl+=, Ctrl+− and Ctrl+0 adjust zoom. F1 opens the modal About box.

The library-backed Git operations do not invoke command-line Git hooks or external filter programs. Git LFS filters, hardware-key signing and an automatic native application updater are outside the current implementation.

## Build and run

Use CMake 3.24 or newer, Ninja, a C++20 compiler, and a native Rust/Cargo toolchain for the statically linked OpenPGP dependency. The Windows build has been exercised with the Visual Studio C++ workload and Rust 1.95 for the MSVC target. The first build downloads pinned source dependencies and the packages in `cmake/openpgp/Cargo.lock`.

```powershell
./build.ps1
./build.ps1 debug
```

On Windows the script selects the x64 Visual Studio toolchain. It configures the application, builds it and runs CTest. The Release folder is `C:/buildfiles/<project-folder>/release/portable/adamgit/`. Copy the **entire folder** to another Windows x64 machine and run `adamgit.exe`. Git, Node.js, Rust, SDL and a Visual C++ redistributable are unnecessary on the destination. The integrated terminal uses Windows’ pseudoconsole facility.

On Debian/Ubuntu Linux, install the build and desktop development packages:

```sh
sudo apt install build-essential cmake ninja-build pkg-config curl libssl-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev \
  libxss-dev libxtst-dev libwayland-dev libxkbcommon-dev wayland-protocols \
  libegl1-mesa-dev libgl1-mesa-dev libasound2-dev libpulse-dev libudev-dev
```

Install a current native Rust toolchain with [rustup](https://rustup.rs/), then build and test:

```sh
./build.sh
./build.sh debug
```

The script finds a standard user-local rustup installation even when Cargo is not on `PATH`. Pass `--skip-tests` to build without running CTest. Launch the Linux Release executable with `~/buildfiles/<project-folder>/release/portable/adamgit/adamgit`. Copy the entire `adamgit` folder when moving the build; the destination needs compatible system runtime and desktop libraries.

On macOS, install the Xcode Command Line Tools (`xcode-select --install`) and the build dependencies with Homebrew:

```sh
brew install cmake ninja openssl@3 rustup
export PATH="$(brew --prefix rustup)/bin:$PATH"
rustup toolchain install 1.95.0 --profile minimal
rustup default 1.95.0
./build.sh
# Use ./build.sh debug for a Debug build.
```

The shell script configures, builds and runs CTest, and also detects Homebrew's keg-only Rust installation. It builds for the host architecture (Apple Silicon or Intel). Launch the Release executable with `~/buildfiles/<project-folder>/release/portable/adamgit/adamgit`. Keep the entire portable folder together.

Linux and macOS share the Unix presets below. For other distributions, install the native SDL build prerequisites and OpenSSL development files with static libraries. Use an architecture-matched Rust toolchain, and put Cargo and Rust on `PATH` before running CMake manually (for a standard rustup installation, run `. "$HOME/.cargo/env"`).

```sh
cmake --preset release-unix
cmake --build --preset release-unix
ctest --preset release-unix
```

These presets stage `adamgit` under `~/buildfiles/<project-folder>/release/portable/adamgit/`. Windows, Linux and macOS each require their own build.

The executable locates fonts, settings, docking layout, recent repositories and the optional account vault relative to its own folder. Use a writable location to retain preferences. Repository operations always target the selected working tree.

When upgrading an existing GitSlop portable installation, copy any `settings.ini`, `layout.ini`, `recent.txt` and `accounts.vault` files from the old folder into the new `adamgit` folder before first launch.

## Tests

| CTest entry | Coverage |
| --- | --- |
| `model` | Settings, scaling limits, commands and activity history |
| `repository` | Temporary working trees and a bare remote, partial staging, commits, merge, rebase replay, clone, fetch, push, pull with auto-stash, worktrees, submodules and account-vault integrity |
| `smoke` | Starts the staged app from another working directory and renders ten frames |
| `ui_end_to_end` | Dear ImGui Test Engine drives the real repository opener, staging and commit controls, patch viewer, editor, terminal, modal dialogs, themes and scaling |

Set `APP_TEST_SCREENSHOTS` to an output directory to capture the UI tests. `repository_tests --public-api` makes an optional read-only GitHub API request. The default suite uses local fixtures.

## Source layout

`src/main.cpp` contains the entry point. `src/app/` holds the application model. `src/ui/` draws and handles widgets. `src/platform/` implements repository, hosting, terminal and filesystem services. The small C ABI bridge in `cmake/openpgp/` connects C++ to rPGP. The app links SDL3, Dear ImGui, libgit2, libssh2, libcurl, libvterm, the editor and the signing library statically.

License and third-party notices ship with the application. The separate UI test binary uses the Dear ImGui Test Engine under its own license.
