#!/bin/sh
# Start the game, or with --launcher the launcher (Red Alert, movies, music, game data).
# The data and saves are in the folder that every Linux build of OpenCNC3D uses.
here=$(dirname "$(readlink -f "$0")")
data="${XDG_DATA_HOME:-$HOME/.local/share}/OpenCNC3D"
# The libraries beside the programs come from Debian, and the certificates are elsewhere here.
if [ -z "${SSL_CERT_FILE:-}" ]; then
    for f in /etc/ssl/certs/ca-certificates.crt /etc/pki/tls/certs/ca-bundle.crt \
             /etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem /etc/ssl/cert.pem; do
        if [ -r "$f" ]; then SSL_CERT_FILE=$f; export SSL_CERT_FILE; break; fi
    done
fi
if [ "${1:-}" = --launcher ]; then
    shift
    exec "$here/opencnc3d-launcher" "$@"
fi
cd "$data" && exec "$here/opencnc3d" "$@"
