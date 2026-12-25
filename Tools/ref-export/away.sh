#!/bin/sh
# Export what moves outside the capital: trains, bears, cable cars. Pass a comma list of parts to do some of them.
set -eu
cd "$(dirname "$0")/away"
exec node --disable-warning=ExperimentalWarning serve.mjs "$@"
