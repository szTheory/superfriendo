; fixtures/scenario/consts.inc - game constants and the documented WRAM map of the "Frog Hop" scenario.
; Original to this repository (06-05c). This file is the authored game specification: frog-hop.s uses it
; as ca65 source, and tools/scenario-model.c reads the same `NAME = value` lines to derive the expected
; semantic values from the input recording. Format: `NAME = decimal|$hex` at line start, then optional
; `; comment`. Keep one definition per line; the model tool rejects anything else it needs and cannot find.

; ---- asset blob layout (scripts/gen-scenario-assets.sh)
ASSET_BG_PAL     = 0
ASSET_OBJ_PAL    = 32
ASSET_BG_TILES   = 64
ASSET_OBJ_ROW0   = 256
ASSET_OBJ_ROW1   = 384
ASSET_MAP        = 512
ASSET_COINS      = 4608
ASSET_SIZE       = 4672

; ---- game rules (all positions in pixels; vertical position and speed are 8.8 fixed point)
PX_START         = 24      ; player world x at power-on
PX_MAX           = 496     ; world is 512 px wide, the frog is 16 px wide
WALK_BASE        = 2       ; px per frame before the run multiplier
RUN_MULT         = 2       ; multiplier while Y is held (walk multiplier is 1)
GROUND_FIX       = $B000   ; player top y (176 px) when standing, 8.8
JUMP_VY          = $FB80   ; -$0480 (-4.5 px/frame), 16-bit two's complement
GRAVITY          = $0030   ; +0.1875 px/frame^2 added while airborne
COIN_REACH_FIX   = $0800   ; a coin is collected only with y >= GROUND_FIX - COIN_REACH_FIX (within 8 px of the ground)
COIN_BASE_SCORE  = 5       ; score per coin = coin table value * COIN_BASE_SCORE (hardware multiply)
SCROLL_BIAS      = 120     ; scroll x = clamp(px - SCROLL_BIAS, 0, SCROLL_MAX)
SCROLL_MAX       = 256
COIN_ROW         = 22      ; tilemap row of the coins (the 16 px frog stands on rows 22 and 23)

; ---- joypad bits as read from $4218 (auto-read word)
PAD_B            = $8000
PAD_Y            = $4000
PAD_LEFT         = $0200
PAD_RIGHT        = $0100

; ---- WRAM map (bank $7E, mirrored at $0000-$1FFF of every system bank)
; Report block, a subset compatible with the S0 report layout (harness reads 16 bytes at $7E:1F00):
RPT_VERSION      = $1F00   ; u8  = 1 once the game has initialised
RPT_NMI_COUNT    = $1F0B   ; u16 NMIs handled since the game started (S0 report nmi_count offset)
; Scenario state block at $7E:1F40 (all u16 little-endian unless noted):
ST_BASE          = $1F40
ST_MAGIC         = $1F40   ; = $4648 ("HF") once initialised
ST_FRAME         = $1F42   ; frames processed (equals RPT_NMI_COUNT)
ST_PX            = $1F44   ; player world x, px
ST_YFIX          = $1F46   ; player top y, 8.8 fixed
ST_VY            = $1F48   ; vertical speed, 8.8 fixed, two's complement
ST_SCORE         = $1F4A   ; score
ST_PAD           = $1F4C   ; last auto-read joypad word
ST_ONGROUND      = $1F4E   ; 1 standing, 0 airborne
ST_COINS         = $1F50   ; coins collected
ST_FACE          = $1F52   ; 0 facing right, 1 facing left
ST_SCX           = $1F54   ; BG1 horizontal scroll last written
ST_COLUMN        = $1F56   ; (px + 8) / 8, from the hardware divider
ST_SPEED         = $1F58   ; horizontal speed last computed from the hardware multiplier
STATE_MAGIC      = $4648
COLLECTED        = $1E00   ; 64 bytes, one per tilemap column, 1 once collected
OAM_SHADOW       = $0200   ; 544 bytes
STACK_TOP        = $1DFF
