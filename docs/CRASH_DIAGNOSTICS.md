# Windows local crash diagnostics (opt-in)

Black Engine's optional crash diagnostics are local and disabled by default.
They do not register an error handler, load DbgHelp, create files, launch a
worker or change Windows Error Reporting policy unless the user explicitly
sets the evidence destination.

Before launching the Windows engine, choose an existing, writable directory on
a local fixed disk that you control. Do not select a shared, network-synced,
public, or untrusted directory. In the PowerShell launching the engine:

~~~powershell
$env:BLACK_ENGINE_CRASH_DIR = 'D:\path\to\existing-private-evidence'
# Launch the engine's existing executable, or the native D3D12 regression test.
~~~

Unset the variable to disable the feature for subsequent launches:

~~~powershell
Remove-Item Env:BLACK_ENGINE_CRASH_DIR
~~~

Relative, UNC, device, alternate-stream, non-fixed-drive, missing and reparse
destinations are refused, including removable drives, network folders, and
reparse-backed directories such as some cloud-synced folders. Choose a private
existing fixed-disk directory instead. Deep canonical local paths are supported
using an internal Win32 extended-length prefix with bounded filename space;
supply an ordinary absolute drive-letter path, not a device path.
No directory is created. The process opens a
unique new timestamp/PID evidence log instead of overwriting existing files.
The breadcrumbs contain fixed lifecycle IDs, elapsed system ticks and numeric
values, not arbitrary log strings, scene/project names, command lines or
environment contents. The D3D12 adapter values identify the selected vendor
and device; the optional driver version is the packed numeric DXGI UMD
version if query succeeds. No adapter serial or machine-identifying LUID is
recorded. The phase IDs are defined in [CrashPhase](../engine/crash_diagnostics.h).
For the adapter phase, a is the PCI vendor ID and b is the device ID (decimal).
For the driver phase, a is the packed version (zero if unavailable) and b is
the HRESULT from the DXGI query. Other lifecycle phases have zero detail by
default.

A process-wide unhandled exception filter requests a single best-effort dump
from a dedicated worker initialized before native GPU creation, waits no more
than ten seconds and continues the previous Windows exception handling policy.
The dump is a MiniDumpNormal for this process only, not a full-memory or kernel
dump. The writer uses bounded I/O callbacks with a 64 MiB ceiling; a completed
file is named .dmp, an incomplete file is never advertised as a valid dump.
Normal exit creates no dump. Breadcrumbs retain the first 128 normal phase
records, with the most recent phase and exception information written on the
crash path. Each log record is bounded and the whole log remains small.
There is no automatic upload, telemetry, external crash service, registry
change, or credential collection.

**Privacy:** even a minimal minidump can contain sensitive stack data, pointers,
module paths and fragments of user state. Treat it as sensitive, keep it under
your control and inspect it before sharing. The process uses the directory's
existing ACLs and does not change Windows permissions or retention policy.
Delete your own unneeded evidence manually. Use an existing private local
directory; this is not designed to resist an unrelated process with permission
to rewrite that directory or its ancestors.

The existing optional D3D12 DRED, debug and lifetime trace diagnostics remain
independent. They can provide useful stderr/device-removal evidence, but do
not prove a hardware fault's cause. Retain the exact executable, matching
debug symbols/PDB and build commit for local analysis with an approved
debugger. This does not resolve the historical intermittent teardown AV.

## Qualification

**28 December 2026 local checkout:** Native Release diagnostics test passed
with a 438-character directory. A normal opt-in wrote a breadcrumb log in
that exact directory; no dump or partial was created. Missing, dot/dot-dot,
trailing separator, device-prefix and alternate-stream destinations were
refused; a real directory symlink was also refused. Only the test's own
log, link and empty directories were removed. The engine rebuilt and seven
application/editor/diagnostics CTests passed. This does not qualify real
exception-context capture or removable/network hardware; those destinations
remain unsupported by design.


The Windows CPU-only diagnostics test exercises registration/default-off,
relative-path refusal, normal exit, numeric breadcrumbs and dump-size boundary
checks without creating a graphics device or deliberately crashing. Native
Windows Release CTest passed on the reference laptop (0.40 seconds); the
production application and D3D12 regression executable also compiled and
linked without running a graphics workload. The test uses an existing canonical
private OS temp directory, since the current build path is a junction and the
production destination guard intentionally refuses it. A separate
explicit self-snapshot hook, compiled only into the dedicated test executable,
exercised the same bounded MiniDumpNormal worker without exception context in
an isolated CPU process with sanitized environment: MDMP signature and 36,314
bytes verified, synthetic dump and log immediately removed; no payload was read.
The real unhandled-exception, exception-context and teardown-crash path remains
best-effort and has not been qualified by a naturally occurring crash in the
current build. In-process
dump writing can fail or block when the process is damaged; no claim is made
about fast-fail, a hard termination, debugger interception, system failure or
all third-party crash handlers. Existing Windows Error Reporting behavior is
not disabled or redirected.

References: [Microsoft MiniDumpWriteDump](https://learn.microsoft.com/en-us/windows/win32/api/minidumpapiset/nf-minidumpapiset-minidumpwritedump),
[bounded I/O callback types](https://learn.microsoft.com/en-us/windows/win32/api/minidumpapiset/ne-minidumpapiset-minidump_callback_type),
[DXGI driver version query](https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-idxgiadapter-checkinterfacesupport).
