/* consumer/replay_grid.h - the S0 chunk and input-queue grid shared by every consumer-side stepper.
 *
 * The runner calls superfriendo_advance once per chunk and queues input events up to the requested target plus the
 * lookahead; the next chunk starts from the ACTUAL progress clock (an instruction may overshoot). Snapshot
 * capture and resume (docs/runner.md) and the trace mode include THIS header so the grid is defined once. */
#ifndef SUPERFRIENDO_REPLAY_GRID_H
#define SUPERFRIENDO_REPLAY_GRID_H

#define S0_ADVANCE_CHUNK 1364u /* one candidate scanline, so one call cannot complete multiple fields */
#define S0_INPUT_LOOKAHEAD 256u /* bounded one-instruction horizon; see docs/decisions/phase3-timing.md */

#endif
