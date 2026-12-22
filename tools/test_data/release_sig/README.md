# Test vectors for the release signature

Made with a throwaway key whose private part was thrown away. They sign no real release: never put these keys into
`keys/` or into an app. A check of `SHA256SUMS` with `SHA256SUMS.sig` must accept `test.pub.pem` and refuse
`other.pub.pem`. Used by `tools/test_release_sign.py`; an app can test its own check with the same files.
The files are compared byte for byte (`.gitattributes`: no line ending changes).
