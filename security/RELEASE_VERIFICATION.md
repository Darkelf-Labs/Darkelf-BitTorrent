# Darkelf BitTorrent Release Verification

Official Darkelf Labs releases provide OpenPGP signatures
and SHA-256 checksums.

## Official Release Signing Key

- Algorithm: Ed25519
- Fingerprint: 8DBBE2991CFA716A7FE72CD7DB31C9DDCDB43D05

## Import the Public Key

    gpg --import Darkelf-Labs-Release-Signing.asc
    gpg --fingerprint 8DBBE2991CFA716A7FE72CD7DB31C9DDCDB43D05

Always compare the fingerprint with the official fingerprint.

## Verify the macOS Installer

    gpg --verify \
      Darkelf-BitTorrent-0.1.9-macOS-arm64.dmg.asc \
      Darkelf-BitTorrent-0.1.9-macOS-arm64.dmg

## Verify Release Checksums

    gpg --verify SHA256SUMS.asc SHA256SUMS
    shasum -a 256 -c SHA256SUMS

## Verify Third-Party Source

    gpg --verify source-SHA256SUMS.asc source-SHA256SUMS
    shasum -a 256 -c source-SHA256SUMS

## Verify Apple Notarization

    xcrun stapler validate Darkelf-BitTorrent-0.1.9-macOS-arm64.dmg

    spctl --assess --type open \
      --context context:primary-signature \
      --verbose=4 \
      Darkelf-BitTorrent-0.1.9-macOS-arm64.dmg

## Release Security

Darkelf BitTorrent v0.1.5 successfully passed:

- All six OpenPGP detached signature checks.
- All nine SHA-256 checksum checks.
- Independent GitHub release download verification.
- Apple notarization validation.
- Apple Gatekeeper assessment.

A GPG trust warning is normal with a fresh keyring.
Verify the signing key fingerprint independently.
