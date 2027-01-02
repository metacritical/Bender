# Bender releases

Bender is a Lisp with a bytecode VM, a native compiler, and standalone AOT
images. Bender's version numbers are independent of Janet's.

## Install

Use the [macOS install guide](https://selfdotsend.com/Bender/g-building.html#install-on-macos)
for Homebrew or a no-sudo build from source. For a prebuilt compiler, download
the macOS `arm64` (Apple Silicon) or `x86_64` (Intel) archive and the matching
`.sha256` file. From the download directory, check and extract the archive:

```sh
shasum -a 256 -c bender-v1.0.0-macos-arm64.tar.gz.sha256
tar -xzf bender-v1.0.0-macos-arm64.tar.gz
export PATH="$PWD/bender-v1.0.0-macos-arm64/bin:$PATH"
bender --version
```

Put the extracted directory somewhere permanent and keep its `bin` and `lib`
together. These archives are not notarized. The source installation routes
are available if macOS blocks the downloaded binary. Native AOT compilation
requires Apple's command-line tools or Xcode even when using a prebuilt
compiler. This release does not provide Linux or Windows packages.

Check `bender build --help` against the installed version before using
development-branch options. The [CLI size measurements](building.md#what-the-compiler-binary-contains)
exclude the rest of the package. Neither the experimental libtcc driver
nor a bundled LLD ships in these archives.

## Package Bender in another tap or package manager

Use the [public source](https://github.com/metacritical/Bender), not an
inherited Janet tag. Pin the Bender release tag **and** commit (Git sources),
or verify the SHA-256 of the exact release archive you download. For Homebrew,
use [`Formula/bender.rb`](https://github.com/metacritical/Bender/blob/master/Formula/bender.rb)
as a starting point. A tap is a Git repository with `Formula/bender.rb`; tap
authors can use `brew tap OWNER/NAME` for a `homebrew-NAME` repository, or
pass an explicit Git URL. Install and test using the fully qualified name:

```sh
brew install OWNER/NAME/bender
brew test OWNER/NAME/bender
```

For other source packages, a **fresh build** followed by
`make install PREFIX=/your/prefix NATIVE_EXECUTORS=1 LDCONFIG=` installs the
complete compiler, not just the executable. Set `DESTDIR` for staging.
Use the same final `PREFIX` when building and installing; the default
module search path is compiled in. Ship `lib/bender` alongside the executable
and test both a dotted-library import and `bender --aot --native` from
outside the checkout. The macOS archive qualifies both automatically.

## Maintainer qualification

AI-authored package runner, using macOS, Xcode/command-line tools, and a
fresh checkout of the release commit:

```sh
BENDER_RELEASE_TAG=v1.0.0 sh scripts/package-macos.sh build/dist
```

Run on each advertised architecture. The release workflow builds the
archives independently, verifies each by extracting it and exercising its
compiler, and publishes only after both builds pass.

## Automatic versions

The AI-authored release workflow runs after the upstream `master` push
passes the test matrix. The version commit also updates the README links to
both Mac packages and their SHA-256 files. `/releases/latest` points to
the stable release. GitHub release notes include direct downloads.

A pushed `vMAJOR.MINOR.PATCH` tag (optionally suffixed `-alpha.N`, `-beta.N`
or `-rc.N`) runs the same matrix. It must identify a commit reachable from
`origin/master` whose header and Meson versions already match the tag.
CI packages that exact revision without moving the branch, rewriting the
tag or deploying an older site. Prereleases and backfills of older versions
leave the latest stable selection alone. Existing packages are compared
byte for byte and never overwritten. Pull requests, forks and manual runs
cannot start publication. The workflow needs permission to push a fast-forward
commit and a new tag atomically, publish releases and deploy GitHub Pages.
It uses the repository token so the version commit does not trigger another run.

After publication, the `homebrew` job waits for the Pages revision check
and updates `Formula/bender.rb` on `master` in a separate commit. This
lets the formula pin the exact release commit. Only the latest stable
release advances the tap. The job verifies tag ancestry, rejects changed
pins for the same version and never force-pushes. If a concurrent push
wins, rerun the failed Homebrew job against the new `master`.

The highest impact since the last stable first-parent tag wins. `feat:`,
`feature:`, `minor:` and subjects beginning with Add, Support, Introduce,
Implement or Enable select minor. `!` before the conventional commit colon,
`BREAKING CHANGE:` or `major:` selects major. Other subjects default to
patch. This heuristic can misclassify changes with ambiguous messages.

Each cycle starts at `alpha`, then advances through `beta`, `rc` and stable
on successive qualifying pushes. A feature or breaking change restarts alpha.
The preview suffix counts first-parent commits since stable, including
version commits. Preview releases are marked as prereleases on GitHub.
The compiler, Meson, packages and release documentation use the same
candidate commit. A separate [documentation workflow](building.md#documentation-site)
can publish the tested site from upstream `master` before a compiler release.
It cannot stamp versions, push commits, create tags or publish packages.
Branch protection or a newer master commit can block publication.

With Python 3 and Git, run `make test-version-policy` for the isolated
history tests. `python3 -B scripts/bender-version.py` previews the decision
locally in a full checkout without writing files or tags. If publication
fails after the atomic push, rerun the failed job with the original artifacts.
