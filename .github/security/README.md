# Security CI

Separate from Native CI. No CodeQL/Scorecard license or external scan token is
required. Jobs use GitHub-hosted Linux runners and do not start the BitTorrent
session or fetch content. Actions are commit-pinned with read-only permissions.

- ASan/UBSan instrument the application and run its native test executables.
  They do not execute the GUI or instrument distro-provided Qt/libtorrent.
- Parser fuzzing exercises catalogue matching, filenames, PDF headers, ETA and
  libtorrent metadata parsing with bounded time and input size. It is a smoke
  check, not comprehensive fuzz coverage; distro libtorrent is uninstrumented.
- Cppcheck and medium/high Bandit findings are advisory reports initially.
  High-severity/high-confidence Bandit findings and credential pattern matches
  fail CI. Review findings; do not silence them indiscriminately.
- Dependency reports list runner packages and dynamically linked libraries.
  They are not a complete SBOM or a vulnerability audit.
- Download artifacts from private Actions runs. No public Scorecard publication,
  repository visibility change, or new paid settings are made.
- Credential checking is intentionally narrow, scans tracked regular files,
  and reports only filenames/pattern categories. It does not scan Git history.

Local deterministic fuzz smoke (no Qt or libtorrent needed):

    c++ -std=c++20 -O1 -DDARKELF_FUZZ_STANDALONE -I src tests/security_fuzz.cpp -o /tmp/darkelf-security-fuzz
    /tmp/darkelf-security-fuzz

The private repository still requires separate runtime tests, dependency
vulnerability scanning, full SBOM generation, and review of provider isolation.
