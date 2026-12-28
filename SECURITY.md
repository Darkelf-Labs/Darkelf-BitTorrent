# Security policy

Darkelf BitTorrent is currently an experimental independent alpha. Only the
latest development version is intended to receive security fixes.

Report vulnerabilities privately using GitHub's private vulnerability reporting
feature, if enabled on this repository, or contact a Darkelf Labs maintainer
privately. Do not open public issues containing secrets, private logs, or
reproducible sensitive exploit information. Include the affected version,
platform, impact, and minimal reproduction with private information removed.

External Python plugins execute with the user's account permissions; only
install trusted providers. They are not sandboxed. Peer protocol encryption
is not anonymity or disk encryption. HTTPS requests retain certificate
validation. Local peer discovery is disabled by default. Downloaded files
should be treated as untrusted.

No security response time or support guarantee is promised during alpha.
