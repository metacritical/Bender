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
compiler, and publishes only after both builds pass. Keep the version in
`src/conf/benderconf.h` and `meson.build` in sync before making a new tag.

If a packaging-only fix is needed after pushing a tag but before publishing,
run `gh workflow run release.yml --ref master -f tag=v1.0.0` with the appropriate
tag. This uses the updated packaging workflow against the unchanged tagged
compiler source.
