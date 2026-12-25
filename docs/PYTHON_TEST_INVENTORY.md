# Python and standalone physics test coverage

The [Python test inventory](../tests/python_test_inventory.json) gives every tracked Python script under `tests/` one reviewed classification. This includes source-fixture generation scripts under `tests/assets/`, which the original unregistered-tests audit did not count.

## Coverage categories

- **workflow:** the file has a direct Python invocation in the named hosted workflow. The invocation declares exact fixture, native executable and SDK dependencies where required.
- **ctest:** the file has a named CMake `add_test` and a hosted workflow that configures, builds and runs that standalone suite without filtering the test out.
- **manual:** a concrete reason and entry instructions explain why the script is not part of ordinary hosted CPU CI. Real DCC host compatibility, native Vulkan/D3D12 raster comparisons, optional NumPy BVG analysis, pinned shader compiler checks and release-specific ZIP verification remain distinct qualification lanes.
- **fixture-generator:** intentional source fixture authoring, not a test assertion. These scripts may rewrite fixture data when invoked; they are not automatically run in CI.

The [coverage guard](../tools/check_python_test_inventory.py) compares the inventory to Git-tracked Python paths and inspects actual workflow shell invocations and named CTest registrations. Comments, similarly named scripts, stale entries and a CTest workflow filtered away from the test cannot satisfy it. It does not import or execute the inventoried scripts. Run it with the [six focused guard tests](../tests/check_python_test_inventory_tests.py):

```sh
python tests/check_python_test_inventory_tests.py
python tools/check_python_test_inventory.py
```

When adding or removing a Python test, update its exact path and entry in the same review. Prefer a bounded CPU CI lane if the required runtime is already present; otherwise explain the exact manual prerequisite and how to invoke the test. A manual entry is not a pass claim. Never add a nominal invocation or rename a test to hide missing coverage.

## Standalone physics in hosted CI

The independent [physics CPU workflow](../.github/workflows/physics-cpu.yml) configures and builds the standalone 2D CMake project on Linux, requires the Python interpreter, and runs its complete CTest suite. The 32 native tests include the recovered trace and sprite-lifetime regressions. Four Python regressions exercise the two built CPU export CLIs: portable golden PPM bytes and invalid output handling, Linux buffered-output failures for demo/replay, and same-file/hardlink/symlink replay alias protection. The portable check also registers on Windows when Python is available; the three Linux-specific checks are deliberately limited to Linux.

```sh
cmake -S tests/2d -B build-2d -DCMAKE_BUILD_TYPE=Release -DBLACK_2D_REQUIRE_PYTHON_TESTS=ON
cmake --build build-2d --parallel 2
ctest --test-dir build-2d --output-on-failure --timeout 90 --no-tests=error
```

The separate Windows headless Crate Lab lane checks out the existing clean pinned Jolt and Bullet reference sources, then builds and runs only the two CPU crate/check and walking/reference executables. These dependencies remain isolated from ordinary Black Engine runtime. The [Crate Lab build and pin contract](3d/crate_lab.md) is authoritative. The Win32 UI/smoke viewer and native GPU graphics tests are separate, not implied by this headless lane.

The [geometry numeric oracle](../tests/geometry_cache_numeric_oracle.py) now has a standalone CPU workflow entry. It cooks two independent bounded fixture caches using the actual scene CLI, independently decodes the wire-format numbers and requires zero numeric difference, then cooks a valid cache with a different authored clock and checks that it is not incorrectly accepted as equivalent. This is separate from the [native preview stream oracle](../tests/geometry_cache_preview_stream_oracle.py), whose actual D3D12/Vulkan raster parity remains manual hardware qualification.

A green coverage inventory is a registration check, not proof of execution. Report the exact hosted workflow and job outcomes once they actually finish, and keep hardware/DCC/manual scope honest.
