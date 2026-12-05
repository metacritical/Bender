#!/bin/sh
# AI-authored. Fetches third-party build dependencies of the micro panel into <dir>
# at pinned revisions; nothing here is vendored in the repository.
#   <dir>/dSFMT   dSFMT v2.2.4 (C port needs it; sha256 as in upstream Makefile)
#   <dir>/luapath/sci, <dir>/luapath/xsys   lua-sci / lua-xsys for the LuaJIT port
#   (the lua-sci and lua-xsys repository roots are the Lua packages "sci" and "xsys")
# Usage: fetch-deps.sh <dir>
set -eu
dir=${1:?usage: fetch-deps.sh <dir>}
mkdir -p "$dir"
if [ ! -f "$dir/dSFMT/dSFMT.c" ]; then
  mkdir -p "$dir/dSFMT"
  curl -fsSL -o "$dir/dsfmt.tar.gz" https://github.com/MersenneTwister-Lab/dSFMT/archive/refs/tags/v2.2.4.tar.gz
  sum=$(shasum -a 256 "$dir/dsfmt.tar.gz" | cut -d' ' -f1)
  [ "$sum" = 39682961ecfba621a98dbb6610b6ae2b7d6add450d4f08d8d4edd0e10abd8174 ] || { echo "dSFMT checksum mismatch" >&2; exit 1; }
  tar -xzf "$dir/dsfmt.tar.gz" -C "$dir/dSFMT" --strip-components=1
fi
fetch_git() { # name url commit dest
  if [ ! -d "$4/.git" ]; then
    git clone -q "$2" "$4"
  fi
  git -C "$4" checkout -q "$3"
}
mkdir -p "$dir/luapath" "$dir/dl"
fetch_git lua-sci  https://github.com/stepelu/lua-sci  3fff59405ce1ea6bdee615669b275ce4ccbd02e8 "$dir/dl/lua-sci"
fetch_git lua-xsys https://github.com/stepelu/lua-xsys aec247aa3a18cdc62338b8eaaec6652fb5127e98 "$dir/dl/lua-xsys"
rm -rf "$dir/luapath/sci" "$dir/luapath/xsys"
/bin/cp -R "$dir/dl/lua-sci" "$dir/luapath/sci"; /bin/rm -rf "$dir/luapath/sci/.git"
/bin/cp -R "$dir/dl/lua-xsys" "$dir/luapath/xsys"; /bin/rm -rf "$dir/luapath/xsys/.git"
