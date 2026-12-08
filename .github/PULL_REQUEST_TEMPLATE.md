## Summary

<!-- Briefly describe what this PR changes and why. -->

## Related ADR / Issue

<!-- Link any related issue or ADR (e.g., Fixes #12, docs/adr/0001-...). -->

## Checklist

- [ ] Follows Single Responsibility Principle and CMake layer boundaries (`docs/adr/0001-architecture-and-tech-stack.md`)
- [ ] Builds cleanly with warnings enabled (`cmake -B build -S . -DOMA_APPS_WARNINGS_AS_ERRORS=ON && cmake --build build`)
- [ ] All offscreen tests pass (`bin/test -V`)
- [ ] QML passes lint (`/usr/lib/qt6/bin/qmllint --unqualified disable src/ui/*.qml`)
- [ ] New UI strings added to `src/i18n/en.json`
- [ ] Verified light & dark Omarchy theme compatibility (if UI changed)
