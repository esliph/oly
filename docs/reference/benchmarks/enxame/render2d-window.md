# The window with `render2d`

[Benchmarks](../README.md)

Frame times of the window drawing through `render2d`. The numbers are absolute, taken on Windows outside Docker, and no gate compares them.

**Status: not measured yet.** The two runs need a Windows machine with a GPU. The tests run the same path on lavapipe (Vulkan on the CPU), whose times say nothing about a GPU.

## How to measure

With a release build and its `assets/` folder beside the executable:

```sh
enxame --scenario S1 --size 100000 --frames 1800 --frame-report s1.json
enxame --frame-report playable.json   # place turrets, then close the window
```

## What the report holds

All times are in nanoseconds.

| Field | Content |
|---|---|
| `frames` | frames drawn |
| `periodP50`, `periodP99` | time between two consecutive frames |
| `renderP50` | CPU time of `render2d.drawFrame` |
| `gpuP50` | from the submit of a frame until the next frame saw its fence signaled: an upper bound of the GPU time, with the queue wait and the CPU time between the two |
| `uploadedChunks`, `framesWithUploads`, `uploadedBytes` | tile chunks sent to the GPU over the whole run |
| `sprites` | sprites in the last frame |

## Results

| Run | Commit | Machine | `periodP50` | `periodP99` | `renderP50` | `gpuP50` |
|---|---|---|---|---|---|---|
| S1, 100 000 | | | | | | |
| playable | | | | | | |
