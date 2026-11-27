# Repository Guidelines

## Project Architecture and Layout

Treat Git submodules as upstream projects; do not mix ordinary feature changes with submodule edits.

Never commit generated files from `build/`, `cmake-build-*`, `out/`.

## Document Creation

Do not create any documents inside the project directory unless explicitly requested by the user. If documentation is necessary without such a request, create it outside the project directory and inform the user of its location.

## Reuse the Existing Infrastructure

Do not build parallel service, action, theming, document, or audio frameworks.

Improve existing infrastructure if the change simplifies the implementation, subject to any explicit scope limits set by the user. This applies to infrastructure in Git submodules. Implement infrastructure behavior in its owning layer.

If the user has not explicitly requested infrastructure changes, obtain the user's agreement before making broad infrastructure changes or including infrastructure changes in a plan requested by the user.

## Feature Replacement Hygiene

When asked to modify a feature, treat the requested result as the only current behavior. Unless the user explicitly requests otherwise, do not leave any remnants of the old behavior in code, comments, or documentation. Remove obsolete implementations, branches, APIs, settings, names, examples, compatibility paths, migration notes, comparisons, historical context, and explanations of why the feature was changed.

## You Are a Lazy Engineer

Implement the behavior required by current workflows with the least code that prevents crashes, document corruption, and other serious consequences. Each of the following criteria strengthens the case for omitting additional handling.

- **Error recovery.** Let an existing error follow its normal failure path if fallback or recovery would not prevent further harm.
- **Preconditions.** Use a precondition if an input has no meaningful interpretation for the operation and callers can uphold the input contract. Note: This does not mean that you are required to document the preconditions. Documentation is subject to other rules.
- **Likelihood and impact.** Omit special handling for a rare condition or a workflow without a current use if the consequences are acceptable.

## Include Format and Ordering

In every header, use angle brackets for **all** includes, including first-party headers. In a `.cpp`/`.mm`, the matching public header and, when present, its private `_p.h` partner are the only quoted includes, written as plain relative filenames (`#include "Class.h"` then `#include "Class_p.h"`, public before private). In a `Class_p.h`, the corresponding public header must be the first include, alone in its own standalone group. Every other header uses its published angle-bracket path.

Platform-split implementation files that share one class header (for example `Class_icu.cpp` and `Class_NSString.mm` both including `Class.h`) treat that shared header as their matching header. Generated headers outside the published include paths may remain quoted.

Separate include groups with one blank line and let `.clang-format` sort each group case-sensitively:

1. Matching headers: the file's public header, then its `_p.h` private header (`.cpp`/`.mm` only). In a `_p.h`, the corresponding public header takes this place.
2. Platform/C and C++ standard library headers.
3. Third-party headers.
4. First-party headers.

Include what the file uses and prefer forward declarations in headers when a complete type is unnecessary.

## C++ Style and Naming

`.clang-format` is authoritative: four spaces, no tabs, attached braces, right-aligned pointers/references, LF endings, and no column limit. Format changed C/C++/Objective-C++ files with `clang-format -i <files>`.

- Use `PascalCase.h/.cpp` matching the primary type. Module-global headers are the established lowercase exception.
- Use `PascalCase` types, `lowerCamelCase` functions/properties/locals, and `m_lowerCamelCase` direct data members. PImpl members have no `m_` prefix.
- Match established namespace and acronym spelling instead of inventing variants.
- Use `#ifndef` guards; do not introduce `#pragma once`.
- Use the target export macro on public ABI classes.
- Make single-argument constructors `explicit`, mark overrides, and initialize pointers.
- Prefer C++20 ranges and `<=>` where they make code clearer. Do not use exceptions for normal control flow; catch only at APIs that can throw, translate the failure there, and preserve useful diagnostics.
- Unless explicitly required, never declare any classes as `final`.

## Prose Style

These rules apply to comments, documentation, README files, help text, and diagnostic messages.

- **Use formal technical writing.** Comments and documentation are normative text, not narration. Each sentence states a fact, a constraint, or a reason, without preamble, impressions, or rhetoric.
- **Do not personify.** Code, files, formats, programs, and tests are not subjects with a will. Do not write says, tells, knows, asks, wants, means, cares, decides, promises, or is told. Use returns, indicates, records, specifies, reports, detects, requires, or rejects instead. Real actors such as the user, the author, or the caller may be subjects.
- **Use terms, not descriptive paraphrases.** Write invalid byte sequence, not bytes that do not decode. Write unpaired surrogate, reverse mapping, and unrepresentable character, not half of one, the way back, and what cannot be spelled. If no common term exists, define one at its first use and keep that name throughout.
- **Headings, group names, and list labels are nouns or noun phrases.** Write Motivation, Behavior, and Rationale, not Why, What it does, and How it works. If a noun works, do not use a what-clause as a subject or object. Write the requested encoding, not what the user asked for.
- **Use if for conditions and where only for places.** Write empty if absent, not empty where there is none. Do not use one to refer back to a noun (such a one, the one it wants). Repeat the noun.
- **Avoid colloquial phrases** such as whatever else, for good, as it stands, on its own, on the way out, at a glance, there and back, is given up on, the rest of why, and and all. Use precise written expressions instead.
- **Write complete sentences.** Do not write fragments, comma splices (two independent clauses joined only by a comma), or rhetorical questions. Do not start a causal statement with So, And so, Which is why, That is why, or Hence. State the cause in the same sentence with because or therefore. Do not address the reader in the second person.
- **Do not use dashes, and do not join clauses with semicolons.** Start a new sentence wherever a sentence break belongs. Use American spelling.
- **Function documentation starts with a verb** (Returns, Decodes, Reads, Rejects). State the return value for each case. Boolean queries read Returns whether ….
- **Do not write a paragraph for what a few words can say.** Comments explain constraints, ownership, lifetimes, and the reason the implementation must take its current form. Do not restate what the signature already shows.
- **Do not write archaeological comments.** Keep the reason the code must be this way now. Remove how it used to be and how it was fixed.
- The same rules apply to Chinese text. Use written language, not colloquial words such as 「别」「搞」「就行」「得（表必须）」「啥」「拿来」「反正」「其实」「说白了」「这玩意儿」. Headings use 「动机」「设计理由」「实现方式」, not 「为什么」「怎么做」. Normative imperatives such as 「不要」「必须」 are not colloquial and remain in use.
- Limit the amount of comments you put in the code to a strict minimum. You should almost never add comments.

## Class Design and PImpl

Stable public APIs use PImpl. Keep `Class.h`, `Class.cpp`, and `Class_p.h` together in the source tree.

Internal classes do not need PImpl; store their members directly with `m_` names.

## User-Facing Text

Write user-facing window, dialog, and page titles, button text, and menu text in Title Case. Use sentence case for all other general user-facing text. Format numbers for the user's locale unless they are special identifiers such as HTTP status codes or require a defined representation such as timecodes. Describe concepts, actions, and results from the user's business perspective; do not over-explain internal implementation details in user-facing copy.

## Configure, Build, and Run

Do not perform any test, build, run, or automatic formatting operations unless explicitly requested by the user. Also do not include any of these operations in the plan unless explicitly requested by the user.

Keep machine-specific paths in CMake cache entries or environment variables, never in source files.

## Testing and Validation

Cover new branches and regressions proportionally, and report exact automated and manual checks. UI changes require screenshots or a short capture, plus checks for keyboard operation, theme variants, scaling, and representative locales. Do not count third-party submodule tests as validation of first-party behavior.

## Commits and Pull Requests

- **Write the commit message as a single line**: an English, sentence-case imperative subject in American spelling. Do not add a body or a mandatory Conventional Commit prefix. Design rationale belongs in code comments or the pull request description, not in the commit message.
- **Commit messages carry no AI attribution.** Do not add `Co-Authored-By` or `Generated with` lines.
- **Each commit does one thing.** Split work into small commits by concern instead of one large commit. If a file contains changes for two commits, take the old content with `git show HEAD:<path>`, apply only one set of changes, commit it, and then restore the complete version. Do not stage the whole file for convenience.
- Every commit must build and pass its tests on its own, including the intermediate states created by splitting.
- **Do not commit without the author's authorization, and above all do not push without it.** Leave the changes in the working tree until the author approves the commit.

A pull request must explain the user-visible result, affected modules, architecture/API choices, compatibility or migration concerns, and the commands/tests run. Link relevant issues. Include before/after visuals for layout changes. Call out action IDs, settings keys, translation changes, dependency/license changes, and submodule pointer bumps explicitly. Keep unrelated formatting, generated output, and local configuration out of the diff.

## Security and Configuration

Never commit credentials, tokens, private service URLs, machine paths, user projects, or generated package-manager state. Validate paths and external-process arguments at boundaries, keep log messages useful without exposing sensitive content, and review the license impact before adding or updating a dependency.
