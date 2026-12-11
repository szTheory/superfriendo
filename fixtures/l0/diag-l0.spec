# fixtures/l0/diag-l0.spec - source of the diag-l0 content and the diag-l0 tick semantics.
# diag-l0 is an original toy machine, not an SNES. scripts/gen-l0.sh encodes the values
# below into 32 bytes at check time; no content bytes are committed (D-15, D-17, FIX-02).
# The generator encodes this table by hand, so any edit here needs the same edit there;
# checks/gen-l0-repro.sh asserts size 32 and the registry magic.

[content]  all fields little-endian
# offset  size  field              value  meaning
0         8     magic              584b514c30000000  'XKQL0' + 3 NUL (docs/identifiers.tsv content_magic)
8         1     version            1      refusal content.version otherwise
9         1     kind               1      1 = diag-l0; refusal content.kind otherwise
10        2     ticks_per_frame    4      1..16
12        2     video_w            32     16 or 32
14        2     video_h            16     16 or 32
16        2     video_h_tall       32     16 or 32; the height used when latch bit 7 is set
18        2     audio_rate         8000   samples per second reported in the audio descriptor
20        2     audio_num          400    samples per frame = audio_num/audio_den on average
22        2     audio_den          3      non-zero; audio_num/audio_den at most 400
24        2     amplitude          4096   at most 32767
26        2     base_half_period   4      at least 1
28        4     reserved           0      refusal content.reserved otherwise

[refusals]  static ids, checked in this order on borrowed bytes before anything is allocated
content.size      size is not 32 (this also refuses ROM-shaped blobs)
content.magic     first 8 bytes differ from the registry magic
content.version   version is not 1
content.kind      kind is not 1
content.reserved  reserved is not 0
content.param     ticks_per_frame 0 or above 16; a dimension not in {16, 32}; audio_den 0;
                  audio_num above 400*audio_den; base_half_period 0; amplitude above 32767
                  (the last two were added so the core never divides by zero or negates an
                  amplitude that has no S16 value)

[tick semantics]  time unit: tick; t is the 0-based tick about to run (progress.ticks before it)
per tick t:
  1. every queued event with at == t is applied: latch = event state, events_applied += 1
  2. latch_xor = rotl64(latch_xor, 1) XOR latch
  3. ticks += 1
when ticks is a multiple of ticks_per_frame, frame F (0-based, F = frames before the increment) completes:
  frames += 1
  video: w = video_w; h = video_h_tall if latch bit 7 is set else video_h; stride = 2*w; format 1
         (15-bit colour, u16 little-endian); 4x4 cell grid, cell i (column i mod 4, row i div 4)
         is 0x7FFF if latch bit i is set else 0x0000; field 0; time_consumed = ticks_per_frame.
         "latch" is the latch value at the tick that completed the frame.
  audio: n = floor((F+1)*audio_num/audio_den) - floor(F*audio_num/audio_den) samples (133, 133,
         134, 133, 133, 134 ... for 400/3). Each sample is stereo with L = R. With latch 0 the
         samples are 0 and phase resets to 0. Otherwise half = base_half_period * (1 + number of
         trailing zero bits of latch), and the sample is +amplitude when (phase div half) is even
         and -amplitude when it is odd; phase += 1 per sample and continues across frames.
         audio_samples_total accumulates n.
superfriendo_read_video describes the last frame completed by the last advance; superfriendo_read_audio describes
all samples produced by the last advance, frame after frame, in order.

[power-on]  at superfriendo_load, policy id l0-splitmix64-v0 (D-22)
scratch_lo and scratch_hi are the first two outputs of splitmix64 seeded with the load seed:
  state += 0x9E3779B97F4A7C15; z = state; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EB; output = z ^ (z >> 31)
Check value: seed 0 gives 0xE220A8397B1DCDAF then 0x6E789E6AA1B965F4. Everything else restarts at zero.

[input]  input_expansion=tick-exact
Events are applied at exactly the tick named by `at`; there is no per-frame expansion (D-18:
frames are a profile rule, not part of the format). port must be 0, state at most 0xFFFF, `at` not
before the current tick and strictly after the previously queued event, at most 16 pending events.
superfriendo_advance takes 1..64 ticks. progress.time_consumed is the tick count of the last advance.
