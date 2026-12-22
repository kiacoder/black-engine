# Vendored ufbx 0.23.1

Upstream: https://github.com/ufbx/ufbx/tree/26a482ae66871d7de36eb722aa060bce95bce274

The three files were retrieved from this exact commit with no source modifications. Black Engine uses the MIT option in the included dual-license `LICENSE`; Black Engine's own BSD-0 license does not replace this upstream license. The pinned source allows offline builds without SDK downloads.

SHA-256 of upstream bytes before any Git line-ending conversion:

- `ufbx.c`: `4a956c26a708e40d82ecb0aeaee54da709d5ba7c144c9642174970059bda7e1d`
- `ufbx.h`: `f787be529af577efc04f3e3e735844a08556718dbb613d1211c2b313d72895dc`
- `LICENSE`: `0dd48ebadf52273c736256325c8f078c03c8bb4facee22a4122de0ad3f615391`

Version macro: `UFBX_HEADER_VERSION ufbx_pack_version(0, 23, 1)`.

The adapter, not ufbx's full feature inventory, defines our supported FBX subset.
