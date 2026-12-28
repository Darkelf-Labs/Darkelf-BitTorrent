# LGPL Library Replacement and Relinking

Darkelf BitTorrent uses dynamically linked Qt frameworks
and other shared libraries.

## User Rights

Users retain the rights granted by the applicable LGPL
licenses, including modification of covered libraries
and reverse engineering for debugging such modifications.

## macOS Application Layout

Bundled frameworks and shared libraries are located in:

Darkelf BitTorrent.app/Contents/Frameworks/

Qt plugins are located within the application bundle.

## Modified Libraries

Users may build compatible modified versions of LGPL
libraries from their corresponding source code.

Library replacement must preserve compatible architecture,
ABI, dependency paths and required runtime interfaces.

## Code Signing

Replacing a bundled library invalidates the original
Developer ID signature and notarization status.

Testing modified libraries should be performed using a
separate application copy rather than the original
signed distribution.

Local signing of modified application copies may be
necessary under macOS security requirements.

The project does not require users to obtain the original
developer's private signing key.

## Verification

The release process must verify a practical library
replacement or relinking procedure before claiming
that this requirement has been satisfied.

This document does not restrict modification,
redistribution or other rights granted by the LGPL.
