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

## Localization

* The XML files in `indra\newview\skins\default\xui\en` (English) define the UI.
* Any file in `indra\newview\skins\default\xui` sans the ones in 'en' folder are localization files and provide localization overrides; they can override any element's attributes (text, icons, position, etc.) and merge in additional children.
* Localization files for other languages apply replacements by matching `name`, and if that is absent, by matching `value`. The element's position/structure within the file must also match.
* `value` based matching is not a viable localization mechanism for text, and should be only used for elements that need to be represented in the localization files, prefer having a `name` attribute.
* If a translation file is missing, mismatched, or not yet updated for a given string, the viewer falls back to the English string.
* Each UI string element that should be localizable needs a `name` attribute in English UI. Matching by `name` is scoped to siblings under the same parent, not the whole file or section.
* When an XML element containing user-facing text lacks a `name` attribute, treat as a defect.
* If a `name` attribute is duplicated among siblings, treat as a defect.
* Missing or incomplete localization in an external PR or a PR by a contributor is never a hard requirement. Do suggest adding/updating localization as an optional improvement.
* Treat missing or incomplete localization in internal PRs and PRs from maintainers as a defect.
* [TOKEN] placeholders are filled in by code. Tokens are case-sensitive and must never be translated or renamed. A token the code does not set is shown to the user literally (e.g. [TOKEN]), with no warning. Brackets are not always placeholders.
* Newlines inside attribute values (e.g. tool_tip, label) are normalized to spaces by the XML parser. Use &#10; for a line break in an attribute.
* Escape &, <, and quotes (&amp;, &lt;, &quot;/&apos;) in translated text.

