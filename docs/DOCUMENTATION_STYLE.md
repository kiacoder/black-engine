# How to write Black Engine docs

Keep the [README](../README.md) a front door: tell readers what the project is, give them a runnable first step, show which platforms are supported, and point to docs, help and licensing. Keep historical status, full logs and benchmark methodology in their own pages. This follows [GitHub's README guidance](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/about-readmes).

Before adding a page, decide what the reader is trying to do:

- **Tutorial:** help a newcomer learn by finishing a guided exercise with a visible result.
- **How-to:** solve one task, with prerequisites, copyable commands and a success check.
- **Reference:** state exact names, units, defaults, limits and failure behavior.
- **Explanation:** explain why the design works, what alternatives were tried and where evidence stops.

These categories follow [Diátaxis](https://diataxis.fr/start-here/). They are navigation aids, not a requirement to split existing pages or create empty folders. Link the canonical page instead of duplicating settings and support tables.

## Before publishing

1. Try commands from the documented checkout and shell. Name external assets or dependencies readers must obtain.
2. Say whether a capability was implemented, tested, hardware-verified or merely planned. For benchmark claims preserve the workload, hardware, commit and result scope.
3. Use descriptive relative links, descriptive image alt text, ordered headings and a single H1. Check changed links against the tracked tree.
4. Date snapshots and preserve old results as historical evidence. When refreshing [repository size](REPOSITORY_SIZE.md), record the exact revision and do not conflate source lines with generated code or fixture data.

## Maintaining the active documentation

- Keep CURRENT_STATUS, NEXT and AI_HANDOFF under 200 lines each. CURRENT_STATUS is the implementation snapshot, NEXT the immediate continuation, AI_HANDOFF the workflow/context. Preserve older complete text through an immutable Git revision and link it from archive/INDEX.md, rather than copying all milestone prose between live pages.
- Date every measured claim and distinguish CMake engine project version, preview tag, demo revision and subsystem/format milestone (VERSION_POLICY.md). Historical ledgers are immutable dated checkpoints, not the live count.
- Check committed Markdown is UTF-8 and links resolve to files tracked by Git. Local-only evidence paths belong in inline code with a clear availability note, and vendored screenshots not included in the repository should be marked omitted. Do not publish private raw captures just to make a link clickable.
