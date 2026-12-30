# Tutorial: Computers, files, memory, and the GPU

**Goal:** Connect the files you see in a folder to the bytes your programs read. **Prerequisite:** Python 3, or just read the printed values in the examples.

A bit has two possible values. Eight bits in a byte can represent 256 distinct values. The same bytes can be text, numbers, pixels or instructions; a format and a program determine the interpretation. A file is persistent data. A process is a running instance of a program, with resources provided by the operating system. RAM holds data currently in use. VRAM or another GPU-accessible allocation holds graphics data; it is not the same as the whole disk or arbitrary CPU memory.

## 1. Inspect two tiny values

Save the following as `bits.py` and run `python bits.py` in its folder (use `py -3` on Windows if needed).

```python
data = bytes([65, 66, 255])
print("bytes:", data.hex(" "))
print("first byte as decimal:", data[0])
print("first byte as binary:", f"{data[0]:08b}")
print("first two as text:", data[:2].decode("ascii"))
print("1080p RGBA8 bytes:", 1920 * 1080 * 4)
assert data[:2].decode("ascii") == "AB"
assert 1920 * 1080 * 4 == 8_294_400
```

**Expected:** `41 42 ff`, `65`, `01000001`, `AB`, and `8294400`. The last number is an ideal tightly packed single image, about 7.91 MiB. It excludes mip levels, alignment, staging copies and buffering. A two-buffer renderer won't necessarily use exactly twice that figure.

## 2. Compare CPU, GPU and storage
Open your operating system's task view. Find the CPU, memory, disk and GPU readouts. Replay a simple local animation and notice they can change independently. A GPU runs many parallel operations; a CPU still supplies commands, coordinates work and may become the limit. A full drive is a storage problem, not evidence that VRAM is full. Task views are useful for coarse observations, not proof about a specific render pass.

**Try it:** Calculate how many bytes tightly packed 3840×2160 RGBA8 needs, then calculate the ideal size for two such images. Explain why this is still not a VRAM usage estimate for an entire engine.

**Expected answer:** 33,177,600 bytes per image; 66,355,200 for two. Depth, textures, alignment, and temporal buffers are not in either count.

**Next:** [Build a rasterizer](Tutorial-First-Rasterizer.md) or read [GPU architecture](GPU-Architecture.md).

**Byte check.** The decimal value 255 fits in one unsigned byte. By itself it is not valid UTF-8. Decoding only the first two bytes yields `AB`, while a hex dump preserves all three values.
