# Darkelf BitTorrent 0.1.9 Security Review

## Authentication

Darkelf BitTorrent does not require centralized user accounts,
application login credentials or a password database.

Optional third-party service credentials are separate from
application-level authentication.

## BitTorrent protocol cryptography

Legacy BitTorrent message stream encryption may use RC4 for
protocol interoperability.

RC4 is not considered modern secure encryption.

The application does not explicitly prefer RC4 when alternative
negotiated modes are available. Strict legacy encryption settings
may still require RC4.

BitTorrent peer encryption must not be interpreted as providing
modern authenticated encryption or guaranteed confidentiality.

BitTorrent v1 SHA-1 identifiers are retained where required for
protocol compatibility.

## Release integrity

Release artifacts are intended to be distributed through HTTPS.

Release integrity is verified through SHA-256 checksums and,
where generated and verified, detached OpenPGP signatures.

macOS distribution uses the project's existing signing and
notarization infrastructure.

## Randomness

Deterministic random generators used exclusively in reproducible
tests are not production cryptographic random generators.

Production security-sensitive randomness and dependency
implementations require separate verification.

## Compiler diagnostics

Compiler warnings must be corrected rather than hidden solely
to satisfy an external security assessment.

Clean native builds and automated tests provide supporting
evidence for release validation.

## Assessment limitations

This document does not certify complete OpenSSF compliance,
elimination of all weak algorithms, or perfect forward secrecy
for every network connection.
