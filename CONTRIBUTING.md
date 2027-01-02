# Contributing

Use an issue or focused pull request for proposed changes. Keep the application
independent of qBittorrent and Jackett. Do not bundle third-party provider
scripts or personal profiles. Preserve existing license notices and document
new dependencies and their licenses. Never commit secrets or build artifacts.

Run CMake tests and the Python plugin-host tests before requesting review:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure
    python3 tests/test_plugin_host.py

For dependency-free checks configure with -DDARKELF_CORE_TESTS_ONLY=ON.
On macOS, follow README.md and run bash build-macos.sh --smoke.
Keep network fixtures deterministic and avoid tests that download live media.

## Automated Testing Policy

All major new functionality must include corresponding automated
tests as part of the proposed change. Contributors must extend the
existing test suite or introduce appropriate new automated tests.

Bug fixes should include regression tests wherever applicable.

### Testing requirements

- Add automated tests for major new features and behavioral changes.
- Test expected behavior, invalid inputs and relevant edge cases.
- Include regression tests for security-sensitive fixes.
- Keep tests deterministic wherever practical.
- Register new native automated tests with CTest where applicable.
- Run applicable automated tests before requesting review.
- Document testing limitations in the pull request.
- Ensure all required CI checks pass before merging.

### Running automated tests

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure
    python3 tests/test_plugin_host.py

### Dependency-free core testing

    cmake -S . -B build-core -DDARKELF_CORE_TESTS_ONLY=ON
    cmake --build build-core --parallel
    ctest --test-dir build-core --output-on-failure

### Continuous integration and security

GitHub Actions provides automated build validation, testing,
static analysis and security checks across supported platforms.

Contributors should review compiler warnings, static analysis
findings, sanitizer failures and security alerts.

### Pull request expectations

Pull requests introducing major functionality must describe
the functionality added, identify corresponding automated
tests and summarize the testing performed.
