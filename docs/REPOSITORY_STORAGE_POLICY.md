# Repository storage and clone policy

This policy limits **future tracked Git blob growth** without breaking offline engine builds, removing validated research evidence, rewriting published history, or silently transferring project files to external storage. The existing main history remains intact.

## Measured baseline

Published `c5610d5` (25 December 2026) has 3,025 tracked blob paths totaling 147,871,127 bytes, or 3,009 unique blobs totaling 147,671,706 bytes. The preceding `0038f80` tree had 164,128,808 tracked bytes. The generated shader subtree fell from 46,547,375 to 30,236,673 bytes; standalone SPIR-V stayed at 9,748,052 bytes and the research subtree at 63,238,730 bytes. Compact generated data is not a reduction in shader features.

The subsequent reviewed build-generation change removes another 226 redundant generated shader headers (27,417,366 tracked bytes). All 226 standalone SPIR-V files retained their exact object identities and sizes (9,748,052 bytes). The new generated-directory ignore file lists only those verified cache filenames; the active manifest now reviews 604 payload identities after removing the 226 obsolete entries and approving that one small marker file. The historical c5610d5 measurements above remain a baseline rather than current repository size.

At this checkpoint the maintainer's full local Git object store reported 90.69 MiB packed and 39.27 MiB loose; GitHub reported repository size 105079 KiB. These are storage measurements with distinct scopes, not measured network transfer sizes. Previously published objects remain in history even if current checkout data is compacted. No historical pack-size reduction or complete LFS migration is claimed.

## Prefer a small checkout

For contributors who need to build the latest main revision but not traverse older commits, use a shallow clone:

```sh
git clone --depth 1 --single-branch https://github.com/kiacoder/black-engine.git
```

For documentation readers or narrowly scoped reviewers, a sparse partial clone can avoid fetching blobs outside the selected directories:

```sh
git clone --depth 1 --filter=blob:none --sparse https://github.com/kiacoder/black-engine.git
cd black-engine
git sparse-checkout set docs wiki
```

A source build may require assets, shaders, vendor sources, fixture data and other tracked files outside a sparse selection. Use the complete working tree for normal offline build and test qualification. Partial clones may retrieve omitted blobs on demand when online; shallow clones omit older history and are not suitable for history-completeness or provenance audits. Do not remove required local data to make a size number smaller.

The Git client (2.56.0.windows.4) exposed shallow, filter and sparse clone options. The actual origin server advertised Git protocol v2 `fetch=shallow wait-for-done filter` during an `ls-remote` read-only query on 25 December; no additional checkout or bandwidth benchmark was created.

## Review and enforce growth

- Keep reproducible build products in ignored build/output directories where appropriate. Track only necessary offline build inputs, fixtures, canonical source and meaningful evidence. Avoid committing duplicate exported media, generated data or downloaded papers when a stable public source link is sufficient.
- Every tracked payload requires a path-specific exact Git object ID and byte-size review regardless of size. The [storage manifest](../tools/repository_storage_budget.json) records 604 active payload identities (829 at the baseline), including generated shader files, explicit model/media/archive/compiled suffixes and any other blob containing NUL or invalid UTF-8 bytes. Those other blobs are classified by streaming Git blob contents, never by running them. An identical reviewed blob at a new path (even with a different suffix) or a same-sized replacement still requires review. A formerly reviewed binary path cannot silently turn into a text pointer without review.
- Any blob at least 512 KiB additionally requires a path-specific exact object ID and byte-size exception with rationale; 20 reviewed exceptions cover large source, shader payloads, models, research evidence and media. These are not advance approval of future replacements.
- Project Horizon showcase replacement (2026-12-25): the obsolete 41,545-byte Alpine still was removed from the current tree. The owner-authorized 1,557,158-byte [silent mountain-base gallery montage](media/project-horizon/mountain-base-gallery.mp4) contains verified stills from the existing public v63 gallery, not live gameplay or music, and its reviewed Git object ID is 5adc3236ade0c8da0077b9667e6fcb3afa59bbe0. Existing aggregate caps are unchanged.
- Four aggregate caps prevent additions of many smaller files from bypassing review: total tracked bytes (129,126,105), identity-reviewed payload bytes (96,605,336), research subtree (64,287,306), generated shader subtree plus standalone shader SPIR-V (13,101,383). Categories can overlap and are evaluated separately. The payload category includes generated shader files, listed file suffixes and other binary-classified blobs. Each cap is recalibrated against the verified compacted tree, with reviewed headroom of 8 MiB total, 2 MiB payloads, 1 MiB research and 512 KiB shaders. Growth over a cap needs explicit maintainer review and documented budget change; reclaimed generated storage cannot silently grow back.
- Prefer compaction, deterministic generation or removing obsolete *future* copies over raising budgets. Deleting formerly approved payloads or reducing formerly large non-payload text files below the threshold is permitted; clean unused identities and exceptions during a reviewed update. All changed payloads, including compact replacements, must receive exact new object identity review. This prevents unreviewed same-size binary churn even when aggregate tree size stays constant. It does not impose a mathematical bound on total historical storage from deliberately approved future replacements.
- Git LFS or other external artifact storage is a separate owner decision: verify hosting, retention, cost, integrity and offline build behavior first. Do not silently migrate checked-in data, rewrite history, force-push, or delete required artifacts to make these checks green.

Run the [storage checker](../tools/check_repository_storage.py) on a clean committed tree or staged changes:

```sh
python tools/check_repository_storage.py
python tools/check_repository_storage.py --index
python tools/check_repository_storage.py --json
python tools/check_repository_storage.py --index --review-plan
```

The index mode inspects staged blobs and the staged manifest, not unstaged file sizes; the default reads committed HEAD blobs and its committed manifest. It does not read or count ignored local captures, build outputs or submodule contents, so those remain outside published size metrics. The checks work with shallow Git history because only a single commit tree or the staged index is required. Run them in a complete checkout: a partial clone may need to fetch omitted blobs for binary classification. The review plan is read-only and intentionally returns failure while unapproved identities or budget issues remain.

For a deliberately proposed new or changed payload or large file, stage the file and run the review plan. It reports exact changed/new payload identities and unused entries without writing the manifest. Inspect source/provenance, necessity, and byte cost, then update only the explicitly reviewed path and identity in the manifest; include large-blob exception rationale where applicable. Record the explanation in the same review. Remove unused entries for intentionally deleted payloads. Stage the reviewed manifest and rerun the guard. If aggregate budget changes are needed, record the justification in the same review. Never approve the whole generated plan blindly, raise a cap, or grant exceptions merely to suppress a failure. A passing guard proves the tree agrees with the manifest, not that someone authorized a change: reviewers must inspect manifest and policy edits.

```sh
git ls-files --stage -- path/to/reviewed-file
git cat-file -s <object-id>
python tools/check_repository_storage.py --index
python tests/repository_storage_budget_tests.py
```

The guard does not measure historical Git pack size, transfer compression, free disk space or LFS contents, and cannot shrink history. The [repository-size methodology](REPOSITORY_SIZE.md) separately describes line counts.
