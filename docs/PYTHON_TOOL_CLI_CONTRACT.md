# Python tool CLI contract

## Scope and compatibility

Black Engine's Python tools comprise multiple different interfaces, not 400 interchangeable public commands. The [reviewed inventory](../tools/tool_cli_inventory.json) records every top-level Python tool, its role, the source-level main/argparse entry point, and references observed in current docs/build/CI. The nested shader verification/helper files are also inventoried separately under their own protocol. These roles are explicit review decisions, not evidence that native tests executed:

- **Supported CLI:** the directly documented public developer/automation commands (including the unified BVG, its directly documented standalone audit/packing operations, scene editor, importer bridges, Black Lab, repository and selected Horizon gates). Shared stderr logger, explicit verbosity and documented stdout/exit status. Existing JSON report schemas remain compatible.
- **Build generator:** specific shader/source generator build protocols; outputs and compiler status remain intact. Do not feed generated text or success markers through a generic logger.
- **Release protocol:** existing release/verification/storage contracts and their documented statuses, reviewed separately. Do not change their machine-readable results or exact acceptance markers without coordinating the consumer.
- **Verification fixture:** test runners and scoped reproducibility/native acceptance probes, including CI fixtures. Their test output, expected failure/status assertions, and test harness protocols are not generic application logging.
- **Report/data producer:** scoped research implementation that produces result data or artifacts; many are exposed as subcommands of the supported BVG interface. Printed result data is not inherently a diagnostic.
- **Research fixture:** individual benchmark, capture, experimental scene transform or replay script. These may have historical profiles or local prerequisites; never run them all merely to test logging.
- **Library:** importable implementation/data component; should not be turned into a command or execute a tool on import.

## Supported command contract

Use the [shared diagnostics helper](../tools/cli_diagnostics.py), which adds --verbose (DEBUG diagnostics; default INFO and above) without modifying root logging configuration. For argparse usage errors retain exit 2. Prefer parse_cli() or the existing add_verbose() + configure() pair. Report expected operational failures through report_error() or cli_failures(); do not hide a genuine failure. Do not send sensitive input contents into logs.

Stdout contains the existing result record, human result summary, or exact consumer-required marker. Keep routine progress and diagnostic details on stderr. Existing JSON-producing commands keep one JSON result on stdout, and scripts with JSON report files retain their file format; compatible human summaries can offer --json separately. Black Lab suite, package_bvg, repository documentation/text and CLI inventory checks support --json. BVG native check/capture preserve human final summaries and their existing run/report files, while failures and detail diagnostics go to stderr. BVG chart refinement progress and shadow bias per-candidate trace now go to debug stderr (the structured reports are unchanged). The unified BVG forwards --verbose to the check/capture delegates, retaining selftest's existing test runner protocol.

Use status 0 for successful operation, 1 for failed acceptance gate/operational error, and 2 for invalid usage. Existing documented exceptions are preserved: BVG incomplete results use 2; Blender/USD bridges and scene editor refusal use 2; scene editor cancellation remains 3 with its original JSON record; some native verifier error conventions differ from generic failure and remain listed per command in the inventory. No runtime gate is made successful merely because logging changed.

## Prevent regression

Run:

    python -B tools/check_tool_cli_contract.py
    python -B tests/tool_cli_contract_tests.py

These stdlib-only checks parse the top-level tool source inventory without importing or executing individual research fixtures. A new/deleted tool must be explicitly classified, and supported CLIs must continue using the shared helper; a newly added stdout print site requires review and inventory update, and direct stderr prints are refused in these supported CLIs. Tests also exercise parser usage, logger levels, failure separation, structured repository-check output, and actual standalone package output/hash-content identity. This is a logging/CLI interface contract, not full runtime or hardware qualification of every inventoried tool.

When adding a public CLI, review actual consumers and choose a role. Add its stdout contract, expected statuses and stdout print-site count before updating the inventory. Do not simply label an actively supported command a research fixture to evade the guard. Port historical fixture scripts only when supporting a workflow that needs their interface; preserve measurement data and old acceptance markers.
