# Security Policy

## Supported Versions

Security fixes are prioritized for the latest Darkelf BitTorrent
development version and current alpha release.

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
has been assessed. No guaranteed response time is offered during alpha.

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
