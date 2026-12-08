# Learn computers and graphics

Use these as practical lessons, in order or independently. Each tutorial starts with a small experiment, gives an expected result, and ends with a change you can try. You do not need Black Engine or a graphics card for the first four lessons. Python examples use the standard library only.

| Lesson | Time | You will be able to… |
|---|---:|---|
| [Computer fundamentals](Tutorial-Computer-Fundamentals.md) | 15–25 min | Explain bits, file bytes, memory, processes, and the difference between CPU and GPU work |
| [Your first rasterizer](Tutorial-First-Rasterizer.md) | 25–45 min | Draw a triangle to a pixel buffer you wrote yourself |
| [Blend pixels in linear light](Tutorial-Linear-Light.md) | 15–25 min | Predict a visible compositing difference and test it |
| [Measure a frame-time budget](Tutorial-Frame-Timing.md) | 15–25 min | Read median and tail latency without confusing a benchmark with FPS |
| [Capture your first real GPU frame](Tutorial-GPU-Frame-Capture.md) | 30–45 min | Follow one pixel or draw from data to shader to final output |

## After the tutorials

Build a small offline demo with a fixed camera, one opaque object, one light and a reproducible timeline. Write down what you expect before rendering. Add one feature at a time: depth, texturing, material response, then shadows or motion. Save one accepted capture for each step. If a change makes it worse, keep the evidence and explain why.

Jump to the matching [reference articles](README.md) when you need definitions, limitations, or sources. A future general-computing track can build from here into operating systems, data representations and networking without assuming anyone already knows how to code.
