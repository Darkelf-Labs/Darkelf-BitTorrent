# Security Policy

## Supported Versions

Security fixes are prioritized for the latest Darkelf BitTorrent
development version and current release.

## Reporting a Vulnerability

Report security vulnerabilities privately through:

https://github.com/Darkelf-Labs/Darkelf-BitTorrent/security/advisories/new

Please include:

- Affected application version and operating system.
- Description and potential security impact.
- Steps to reproduce the vulnerability.
- Relevant diagnostics with private information removed.

Do not disclose sensitive vulnerabilities in public GitHub issues.

## Coordinated Vulnerability Disclosure

Reports will be reviewed according to severity and available
maintainer resources. Maintainers will coordinate disclosure
with reporters and provide remediation updates when available.

Public disclosure should be coordinated after a fix or mitigation
has been assessed. No guaranteed response time is offered at this time.

## Security Architecture

- HTTPS certificate validation remains enabled.
- BitTorrent protocol encryption does not provide anonymity
  or encryption of downloaded files.
- Local peer discovery is disabled by default.
- External Python plugins run with user permissions and are
  not sandboxed. Only trusted providers should be installed.
- Downloaded files must be treated as untrusted.

## Automated Security Testing

Darkelf BitTorrent uses:

- CodeQL for C++ and Python static analysis.
- Security CI.
- OpenSSF Scorecard.
- Dependabot.
- Cross-platform native build and core tests.

Security workflow results:

https://github.com/Darkelf-Labs/Darkelf-BitTorrent/actions


## Cryptographic Security Policy

Darkelf BitTorrent delegates cryptographic operations to established
libraries and platform security implementations.

### Provider HTTPS transport

The default Python provider HTTPS context requires TLS 1.2 or newer,
certificate validation and hostname verification.

Default TLS 1.2 cipher selection uses ephemeral ECDHE key exchange
with AES-GCM or ChaCha20-based cipher suites. TLS 1.3 cipher selection
is managed by the underlying TLS implementation.

These requirements describe the default provider HTTPS context.
They do not establish equivalent protection for every application
network connection or third-party plugin.

### BitTorrent peer transport

The application supports legacy BitTorrent protocol encryption through
libtorrent for interoperability with existing peer networks.

The current peer encryption configuration can negotiate RC4.
Legacy peer encryption must not be relied upon for modern
confidentiality, authenticated communication or anonymity.

Users should obtain content from trusted sources and independently
verify authenticity using trusted publisher signatures when available.

### Release integrity

Release verification mechanisms may include SHA-256 checksums,
detached OpenPGP signatures, Apple Developer ID signing and
Apple notarization.

### Security maintenance

Cryptographic dependencies and transport configurations should be
reviewed regularly. Security-sensitive changes must include appropriate
automated regression tests and documentation of relevant limitations.
