#!/bin/sh
# AI-authored compiler wrapper. Record actual object generation and link
# requests, including the stock single command that does both.
set -eu

compile_only=no
output=no
for arg do
    case "$arg" in
        -E|-M|-MM|-fsyntax-only) exec "$WPO_CYCLE_CC" "$@" ;;
        -c) compile_only=yes ;;
        -o) output=yes ;;
    esac
done
if [ "$output" = yes ]; then
    for arg do
        case "$arg" in
            "$WPO_CYCLE_IMAGE.c"|"$WPO_CYCLE_IMAGE-native/"*.c)
                printf 'compile %s\n' "${arg##*/}" >> "$WPO_CYCLE_CC_LOG" ;;
        esac
    done
    if [ "$compile_only" = no ]; then
        printf '%s\n' link >> "$WPO_CYCLE_CC_LOG"
    fi
fi
exec "$WPO_CYCLE_CC" "$@"
