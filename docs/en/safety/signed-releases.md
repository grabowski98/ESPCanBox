# Signed releases

A checksum next to a file proves only that the download is complete: whoever can replace the file can
replace the checksum too. A signature proves that the maintainer's private key signed exactly this
list of checksums. That key is not in the repository and not on GitHub.

> [!NOTE]
> **From which release**
>
> A release is signed when it has the file `SHA256SUMS.sig`. 2.5.2 is the first one;
> older releases have no signature. The device itself does not check the signature; you check the files on a computer
> before you flash them.

## Check a download

Put the images, `SHA256SUMS` and `SHA256SUMS.sig` of one release into one directory. In a copy of this
repository that you trust:

```bash
python -I tools/release_sign.py verify DIR
```

`signature valid` and exit code 0 = the listed files are the signed ones. `NOT SIGNED`,
`BAD SIGNATURE` or `CHANGED` = do not flash. The tool needs Python and `openssl` 3 (Git for Windows
brings it). The same with `openssl` alone:

```bash
openssl dgst -sha256 -verify keys/release.pub.pem -signature SHA256SUMS.sig SHA256SUMS
sha256sum -c --ignore-missing SHA256SUMS
```

Take the public key from a copy you already had, or compare it with an older one: a key downloaded
together with a forged release proves nothing.

## What it protects against

- Yes: files or checksums replaced in a release, for example after somebody took over the GitHub
  account, or on the way to you.
- No: a harmful change that was already in the code or in the build before signing. The signature says
  who released the files, not that they are free of faults.
- No: an old release offered as a new one. Its signature stays valid, so look at the version in the
  file name.
- No: somebody with a USB cable at the board. The boot loader of the chip takes any program.

## Your own builds

You do not need a signature to build and flash your own program. If you publish your own version for
other people, use your own keys, so that your users trust you and not this project:

1. Make two key pairs, a main and a spare one, in a directory outside the repository. The tool asks
   for a passphrase for each and refuses a directory inside a repository:

    ```bash
    python -I tools/release_sign.py new-keys KEYDIR
    ```

2. Replace `keys/release.pub.pem` and `keys/spare.pub.pem` with yours. Keep `*.key.pem` out of the
   project; keep the spare key and a copy of the main key on a USB stick somewhere else.
3. For every release, on your own computer, after the tests: compare the commit of the build, then

    ```bash
    python -I tools/release_sign.py sign DIR --key KEYDIR/release.key.pem
    ```

    It checks every file against `SHA256SUMS`, asks for the passphrase and writes `SHA256SUMS.sig`.
    Publish that file with the release.

An app can check the same signature: ECDSA P-256 with SHA-256, DER, over the exact bytes of
`SHA256SUMS` (on Android `SHA256withECDSA`). `release_sign.py public` prints the public keys as
base64, and `tools/test_data/release_sig/` has files to test the check with. Such an app must also
compare the version and the variant in the signed file name with what it is about to flash.

## A lost or stolen key

- **Main key or its passphrase lost:** sign with the spare key; everybody already trusts it. Then make
  a new spare key and add its public part.
- **Key stolen:** sign the next release with the other key, remove the stolen key's public file, and
  say so in the release notes and in `SECURITY.md`. Older copies trust the stolen key until they are
  updated.
- **Both lost:** make a new pair and announce it; nobody can tell it from a forged one by the
  signature alone.
