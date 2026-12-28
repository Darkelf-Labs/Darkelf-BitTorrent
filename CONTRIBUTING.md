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
