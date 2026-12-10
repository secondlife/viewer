# Code review guidance

## Review scope

* Prioritize actionable defects introduced by the change.
* Flag safety nits, typos, and other minor issues.
* Do not request unrelated refactoring or broad modernization, but do notify of such opportunities.
* Follow existing local conventions; leave mechanical formatting to tooling.
* If a pre-existing unrelated issue is found, mention it separately without requesting a change.

## Build and testing

* Automated builds and tests also cover external-contributor PRs, but may require a maintainer to trigger them.
* External PR builds omit proprietary libraries for licensing reasons. Do not flag their absence as a build configuration defect or request that they be enabled.
* Do not request build links, build-status statements, or manual build confirmation in PR descriptions.
* Missing or pending build results are not themselves code defects. Leave CI enforcement to repository checks.
* Do not claim a build or test passed unless its result is available.
* Recommend regression tests where practical; identify interactive verification separately from automated coverage.
* The codebase is mid-transition from the legacy CxxTest-based harness (`LL_ADD_PROJECT_UNIT_TESTS`, `LL_ADD_INTEGRATION_TEST`) to GoogleTest (`ll_add_gtest`). Both patterns are currently valid and coexist across modules;

## Platform compatibility

* Preserve compatibility with Windows (x86-64), Linux (x86-64), and macOS.
* Platform specific code is guarded by LL_WINDOWS, LL_LINUX, and LL_DARWIN definitions.
* Consider all supported platforms when reviewing platform-dependent code.

