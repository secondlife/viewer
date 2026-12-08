# Code review guidance

## Build and testing

- Automated builds also cover external-contributor PRs, but may require a maintainer to trigger them.
- External PR builds omit proprietary libraries for licensing reasons. Do not flag their absence as a build configuration defect or request that they be enabled.
- Do not request build links, build-status statements, or manual build confirmation in PR descriptions.
- Missing or pending build results are not themselves code defects. Leave CI enforcement to repository checks.
- Do not claim a build or test passed unless its result is available.
- Recommend regression tests where practical; identify interactive verification separately from automated coverage.

## Platform compatibility

- Preserve compatibility with Windows (x86-64), Linux (x86-64), and macOS.
- Consider all supported platforms when reviewing platform-dependent code.
