# Public keys of the release signature

`*.pub.pem` here are the public keys that sign `SHA256SUMS` of a release (ECDSA P-256): `release.pub.pem` is the main
one, `spare.pub.pem` is used when the main one is lost. A signature of any key in this directory is accepted.
No `*.pub.pem` file here yet = the releases are not signed yet.

Private keys (`*.key.pem`) never belong here. How to check a download, sign your own builds or replace a key:
[docs/en/safety/signed-releases.md](../docs/en/safety/signed-releases.md).
