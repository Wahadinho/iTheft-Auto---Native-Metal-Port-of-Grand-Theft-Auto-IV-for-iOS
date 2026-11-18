Same symptom on **Adreno 740** (SM8550, Retroid Pocket 6, Linux 7.2, msm), with another static
recompilation using the same engine family (plume Vulkan backend, XenosRecomp shaders): GTA IV.
Here the corruption also shows as a steady stream of GPU page faults, which makes it measurable:

    *** gpu fault: ttbr0=... iova=0000ba66f238d340 dir=READ type=TRANSLATION source=UCHE

~1000-2000 faults/s outdoors (garbage in iova bits 32-47, stable low bits); after some hours one
of them ends in a hangcheck recover and VK_ERROR_DEVICE_LOST. RADV (same code) is clean.

Faults per 15 s on a fixed input replay (Mesa main d8cfbe8, with a local env var that ORs a mask
into `flushes` in `tu6_emit_flushes()`, the same way TU_DEBUG=flushall does):

| setting | faults / 15 s | fps |
|---|---|---|
| none (sysmem) | ~14-32k | 50 |
| GMEM | ~20k | 49 |
| TU_DEBUG=flushall (GMEM) | 0 | 28 |
| TU_DEBUG=flushall,sysmem | 2264 | 39 |
| mask 0x200 (WAIT_FOR_ME) | 27617 | 50 |
| mask 0x202 | 1798 | 44 |
| mask 0x383 | 525 | 39 |
| mask 0x38F | 77 | 37 |
| mask 0x002 alone | GPU hang | |
| IR3_SHADER_DEBUG=nopreamble / nouboopt | no change | |

So on a740 WAIT_FOR_ME alone (the a725 fix) is not enough; waits plus CCU clean+invalidate of
both depth and color get close. An app-side `vkCmdPipelineBarrier` (global memory barrier) before
every draw, which also ends the render pass, removes the faults too (50 -> 29 fps). Happy to test
patches; repro is deterministic within a minute.
