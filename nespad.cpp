#include <stdio.h>
#include "hardware/pio.h"
#include "hardware/gpio.h"
#include "hardware/timer.h"
#include "nespad.h"

#define nespad_wrap_target 0

// The program clocks NESPAD_READ_BITS bits. 18 so SNES controllers
// (which share the NES latch/clock/data protocol but shift out 16 bits:
// B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R + 4 ID bits) are read in full.
// Plain NES controllers simply shift out low for bits 9-16;
// nespad_read_finish() detects that and masks the result back to 8 bits.
// Clocks 17-18 tell an idle SNES pad from an empty port, see nespad_decode().
// 32 with NESPAD_SNES_MOUSE: the SNES Mouse sends its Y and X motion bytes in
// clocks 17-32.
#if NESPAD_SNES_MOUSE
#define NESPAD_READ_BITS 32
#else
#define NESPAD_READ_BITS 18
#endif
// "set x, NESPAD_READ_BITS - 1  side 1": the bit counter.
#define NESPAD_SET_X (0xf020 | (NESPAD_READ_BITS - 1))
// SNES read timing, as the console does it: 12 uS latch, clock held high for
// 6 uS after the latch falls, then 6 uS clock low / 6 uS high per bit. The pad
// shifts on the rising edge. Data is sampled 4 uS after the falling edge:
// - 2 uS before the rising edge, so it also reads correctly when several state
//   machines share one clock and latch pin (Murmulator M1/M2) and run up to
//   1 uS out of phase (@javavi, pico-infonesPlus PR #167).
// - 10 uS after the previous rising edge and after the latch falls. The SNES
//   Mouse is a microcontroller that needs this time: with the first clock
//   falling together with the latch and the data sampled 1 uS after the
//   falling edge, its motion kept being reported after the mouse had stopped.
// RĪGA-8 (74HC165 pads on 1.2 m cables): the clock is held LOW through the latch pulse and the 6
// steps after it, and every step is NESPAD_SLOW us (see nespad_begin). Extra margin only: the R1
// fault of 24 Dec (every press read as RIGHT, the grounded serial input landing in bit 7) was the
// main board's 1 k series resistors on CLK and LATCH (R71/R72/R76/R77): the slow CLK edge at the
// pad let the 74HC165's non-Schmitt clock input shift twice when its output pulled DATA low, and
// LATCH behind 1 k picked up CLK's edges and reloaded the chip mid-read. They are 100 R now
// (riga-8 01-main-board/eco-r2.md, ECO 1). The first rising edge still comes after
// A is read, so NES and SNES pads read as before.
#if defined(RIGA8_BOARD)
#define NESPAD_LATCH_SIDE 0x0000 // side 0: clock low during the latch
#define NESPAD_SLOW 4
#else
#define NESPAD_LATCH_SIDE 0x1000 // side 1: clock high during the latch
#define NESPAD_SLOW 1
#endif
static const uint16_t nespad_program_instructions[] = {
    //     .wrap_target
    0xD020, //  0: irq    wait 0          side 1
    (uint16_t)(0xEA01 | NESPAD_LATCH_SIDE), //  1: set    pins, 1         side 1 (RĪGA-8: 0) [10]
    (uint16_t)((NESPAD_SET_X & ~0x1000) | NESPAD_LATCH_SIDE), //  2: set    x, NESPAD_READ_BITS - 1   side 1 (0)
    (uint16_t)(0xE500 | NESPAD_LATCH_SIDE), //  3: set    pins, 0         side 1 (RĪGA-8: 0) [5]
            //  bitloop:
    0xA342, //  4: nop                    side 0 [3]
    0x4101, //  5: in     pins, 1         side 0 [1]
    0x1544, //  6: jmp    x--, bitloop    side 1 [5]
    //     .wrap
  };
// Derive program length from instruction array
#define NESPAD_PROG_LEN (sizeof(nespad_program_instructions) / sizeof(nespad_program_instructions[0]))
static const struct pio_program nespad_program = {
    .instructions = nespad_program_instructions,
    .length = NESPAD_PROG_LEN,
    .origin = -1,
};

static inline pio_sm_config nespad_program_get_default_config(uint offset)
{
  pio_sm_config c = pio_get_default_sm_config();
  sm_config_set_wrap(&c, offset + nespad_wrap_target, offset + (NESPAD_PROG_LEN - 1));
  sm_config_set_sideset(&c, 1, false, false);
  return c;
}

#if defined(PICO_RP2350)
#define NES_NUM_PIOS 3
#elif defined(PICO_RP2040)
#define NES_NUM_PIOS 2
#else
#define NES_NUM_PIOS 2
#endif

static PIO pio[2];
static int8_t sm[2] = {-1, -1};
static bool second_pad = false;
static bool read_pending = false;
static uint32_t read_done_us = 0; // time_us_32() when the last read came out of the FIFOs
#if NESPAD_SNES_MOUSE
static uint8_t clk_pin[2];
static uint8_t lat_pin[2];
#endif

// Cache program once per PIO instance
static int program_offset[NES_NUM_PIOS];      // valid only if program_added[i] is true
static bool program_added[NES_NUM_PIOS] = {}; // default-initialized to false

uint8_t nespad_states[2] = {0, 0};
// Full 16-clock read in SNES serial order: bit0=B, 1=Y, 2=Select, 3=Start,
// 4=Up, 5=Down, 6=Left, 7=Right, 8=A, 9=X, 10=L, 11=R (1 = pressed).
// A plain NES controller only populates bits 0-7 (A,B,Select,Start,dpad) —
// for those pads this is identical to nespad_states[].
uint16_t nespad_states_ext[2] = {0, 0};
uint16_t nespad_raw_ext[2] = {0, 0};
static uint32_t raw_full[2]; // the whole read, NESPAD_READ_BITS bits, 1 = low on the wire
// RĪGA-8: the LED data line runs next to the port signals; riga8lights.cpp waits until its last
// frame has left the wire. Weak: boards without it link to nothing.
extern void ledsWaitIdle() __attribute__((weak));
// Debug builds only (-DNESPAD_LOG=1, RĪGA-8): a UART log of the ports (stdio, UART0 on the debug
// pads: TX GPIO 28, 115200): a line whenever a port's raw word changes (at most 40 lines a
// second), and every 5 s a summary per port. Off in releases: each line costs ~1.5 ms.
#ifndef NESPAD_LOG
#define NESPAD_LOG 0
#endif
#if NESPAD_LOG && !defined(RIGA8_BOARD)
#undef NESPAD_LOG
#define NESPAD_LOG 0
#endif
#if NESPAD_LOG
static uint32_t log_last[2] = {0xFFFFFFFFu, 0xFFFFFFFFu};
static uint32_t log_reads[2], log_changes[2], log_tailbad[2];
static uint32_t log_window_us, log_lines, log_summary_us;
#endif
uint8_t nespad_padtype[2] = {NESPAD_TYPE_UNKNOWN, NESPAD_TYPE_UNKNOWN};
nespad_mouse_state nespad_mouse[2] = {};
uint8_t nespad_state = 0;

#if NESPAD_SNES_MOUSE
// Reads without the mouse signature before a port stops being a mouse. One bad
// read (a wobbly plug) must not unplug the mouse from the game.
#define NESPAD_MOUSE_MISSES 4
// Most sensitivity pulses sent after the mouse is detected, see
// nespad_read_finish(). Three reach 0 from any setting; the fourth is spare
// for a mouse that powers up in an undefined state.
#define NESPAD_MOUSE_MAX_PULSES 4
static uint8_t mouse_misses[2];
static uint8_t mouse_pulses[2]; // sensitivity pulses sent since detection
static uint8_t mouse_speed[2];  // sensitivity the mouse reported last (0-2)
#endif
bool nespad_begin(uint8_t padnum, uint32_t cpu_khz, uint8_t clkPin, uint8_t dataPin,
                  uint8_t latPin, PIO _pio)
{
  if (padnum > 1)
    return false;
  if (padnum == 1)
    second_pad = true;

  pio[padnum] = _pio;
  int pio_idx = pio_get_index(_pio);
#if NESPAD_SNES_MOUSE
  clk_pin[padnum] = clkPin;
  lat_pin[padnum] = latPin;
#endif

  // Claim an SM first
  if ((sm[padnum] = pio_claim_unused_sm(pio[padnum], true)) < 0)
    return false;

  // Load program once per PIO instance
  if (!program_added[pio_idx])
  {
    if (!pio_can_add_program(pio[padnum], &nespad_program))
      return false;
    program_offset[pio_idx] = pio_add_program(pio[padnum], &nespad_program);
    program_added[pio_idx] = true;
  }
  uint offset = (uint)program_offset[pio_idx];

  pio_sm_config c = nespad_program_get_default_config(offset);
  sm_config_set_sideset_pins(&c, clkPin);
  sm_config_set_in_pins(&c, dataPin);
  sm_config_set_set_pins(&c, latPin, 1);
  pio_gpio_init(pio[padnum], clkPin);
  pio_gpio_init(pio[padnum], dataPin);
  pio_gpio_init(pio[padnum], latPin);
  gpio_set_pulls(dataPin, true, false);
  pio_sm_set_pindirs_with_mask(pio[padnum], sm[padnum],
                               (1u << clkPin) | (1u << latPin),
                               (1u << clkPin) | (1u << dataPin) | (1u << latPin));
  sm_config_set_in_shift(&c, true, true, NESPAD_READ_BITS);
  sm_config_set_clkdiv_int_frac(&c, (uint16_t)(cpu_khz / 1000 * NESPAD_SLOW), 0); // NESPAD_SLOW us a step

  pio_set_irq0_source_enabled(pio[padnum], (pio_interrupt_source)(pis_interrupt0 + sm[padnum]), false);
  pio_sm_clear_fifos(pio[padnum], sm[padnum]);

  pio_sm_init(pio[padnum], sm[padnum], offset, &c);
  pio_sm_set_enabled(pio[padnum], sm[padnum], true);
  printf("PAD%d: clk GPIO %u, data %u, latch %u, PIO %d SM %d, %u us a step, clock %s during latch, %d bits\n",
         padnum + 1, clkPin, dataPin, latPin, pio_idx, sm[padnum], (unsigned)NESPAD_SLOW,
         NESPAD_LATCH_SIDE ? "high" : "low", NESPAD_READ_BITS);
  return true;
}

// Initiate nespad read. Non-blocking; result will be available in ~235 uS
// (~400 uS with NESPAD_SNES_MOUSE) via nespad_read_finish(). Does nothing
// while a read is pending, so a second start cannot queue a second result in
// the FIFO. Must first call nespad_begin() once to set up PIO.
void nespad_read_start(void)
{
  if (read_pending)
    return;
  read_pending = true;
  // The trigger is clearing IRQ 0, which the SM sets with "irq wait 0" and then waits on. After a
  // read the SM still runs about 8 cycles (1 us each: clkdiv = clk_sys in MHz) before it gets
  // there: a clear in that gap is lost, the SM then waits for good, and nespad_read_finish()
  // blocks forever (a black screen at power-on when two reads came back to back). Wait, at most
  // 50 us, until every SM is at the "irq wait" (instruction 0) and the flag is set: then it waits.
  const uint32_t t0 = time_us_32();
  for (int i = 0; i < (second_pad ? 2 : 1); i++)
  {
    if (sm[i] < 0)
      continue;
    const uint at = (uint)program_offset[pio_get_index(pio[i])];
    while ((pio_sm_get_pc(pio[i], (uint)sm[i]) != at || !pio_interrupt_get(pio[i], 0)) &&
           time_us_32() - t0 < 50 * NESPAD_SLOW)
      tight_loop_contents();
  }
  if (ledsWaitIdle)
    ledsWaitIdle(); // no LED data on the wire during the read
  // Both ports' SMs share pio1's IRQ 0 and may tick up to 1 us apart, and the PC can already show
  // instruction 0 during the last jmp's delay cycles: the test above can then pass while one SM is
  // still on its way. 8 steps (NESPAD_SLOW us each) and 4 us after the last read every SM is parked.
  while ((uint32_t)(time_us_32() - read_done_us) < 8 * NESPAD_SLOW + 4)
    tight_loop_contents();
  pio_interrupt_clear(pio[0], 0);
  if (second_pad)
  {
    pio_interrupt_clear(pio[1], 0);
  }
}

#if NESPAD_SNES_MOUSE
// One SNES Mouse motion byte as it was clocked in: bit 0 the direction, bits
// 1-7 the magnitude MSB first. Sign-and-magnitude, not two's complement.
static int32_t nespad_mouse_axis(uint32_t bits)
{
  int32_t mag = 0;
  for (int i = 1; i < 8; i++)
  {
    mag = (mag << 1) | (int32_t)((bits >> i) & 1);
  }
  return (bits & 1) ? -mag : mag;
}

// Step a SNES Mouse to its next sensitivity (0 -> 1 -> 2 -> 0) the way a
// console does it: one clock pulse while latch is high. Only called between
// reads, while the SM waits on "irq wait 0" with latch low and clock high, so
// SIO takes the two pins over at those levels and hands them back unchanged;
// the SM does not notice. ~30 uS.
static void nespad_mouse_speed_pulse(int padnum)
{
  const uint clk = clk_pin[padnum];
  const uint lat = lat_pin[padnum];
  gpio_put(clk, 1);
  gpio_put(lat, 0);
  gpio_set_dir(clk, GPIO_OUT);
  gpio_set_dir(lat, GPIO_OUT);
  gpio_set_function(clk, GPIO_FUNC_SIO);
  gpio_set_function(lat, GPIO_FUNC_SIO);
  gpio_put(lat, 1);
  busy_wait_us_32(12);
  gpio_put(clk, 0);
  busy_wait_us_32(6);
  gpio_put(clk, 1);
  busy_wait_us_32(6);
  gpio_put(lat, 0);
  busy_wait_us_32(6);
  pio_gpio_init(pio[padnum], clk);
  pio_gpio_init(pio[padnum], lat);
}
#endif

#if defined(RIGA8_BOARD)
bool r8InspectPad = false;
static bool r8ValidPad(uint32_t raw)
{
  return (raw & 0x3ff00u) == 0x3ff00u && (raw & 255) != 255;
}
#endif

// Finish nespad read. Ideally should be called ~235 uS after
// nespad_read_start(), but can be sooner (will block until ready), or later
// (will introduce latency). Does nothing when no read is pending. Sets
// nespad_states[] (legacy 8-bit view, 1 = pressed: 0x01=A/B, 0x02=B/Y,
// 0x04=Select, 0x08=Start, 0x10=Up, 0x20=Down, 0x40=Left, 0x80=Right — first
// name NES pad, second SNES pad) and nespad_states_ext[] (full SNES-order
// 12-button word, see declaration). Must first call nespad_begin() once to set
// up PIO. Result will be 0 if PIO failed to init (e.g. no free state machine).
static uint16_t nespad_decode(int padnum)
{
  if (sm[padnum] < 0)
    return 0;
  // Right-shift was used in sm config so bit order matches NES controller
  // bits used elsewhere in picones, but does require shifting down...
  uint32_t raw = (pio_sm_get_blocking(pio[padnum], sm[padnum]) >> (32 - NESPAD_READ_BITS)) ^
                 (0xFFFFFFFFu >> (32 - NESPAD_READ_BITS));
  nespad_raw_ext[padnum] = (uint16_t)raw;
  raw_full[padnum] = raw;
#if defined(RIGA8_BOARD)
  // Port B on the soldered R1: DS on the 165 is grounded. Preserve the
  // raw word for diagnosis, but never turn a broken tail into SNES buttons.
  if (padnum == 1 && !r8InspectPad && !r8ValidPad(raw))
  {
    nespad_padtype[padnum] = raw ? NESPAD_TYPE_NES : NESPAD_TYPE_UNKNOWN;
    return 0;
  }
#endif
#if NESPAD_SNES_MOUSE
  // SNES Mouse: ID nibble 0001, which no pad and no empty port sends. Checked
  // before the SNES test, which its buttons and sensitivity bits (clocks 9-12,
  // where a pad has A,X,L,R) would pass. Not a pad, so it reports through
  // nespad_mouse[] and leaves the button state at 0.
  if ((raw & 0xF000) == 0x8000)
  {
    if (nespad_padtype[padnum] != NESPAD_TYPE_MOUSE)
    {
      nespad_padtype[padnum] = NESPAD_TYPE_MOUSE;
      mouse_pulses[padnum] = 0;
    }
    mouse_misses[padnum] = 0;
    // Clock 9 right button, 10 left, 11-12 sensitivity (MSB first).
    mouse_speed[padnum] = (uint8_t)((((raw >> 10) & 1) << 1) | ((raw >> 11) & 1));
    nespad_mouse_state &m = nespad_mouse[padnum];
    m.buttons = (uint8_t)(((raw >> 9) & 1) | (((raw >> 8) & 1) << 1));
    // Motion only counts once the mouse is at its lowest sensitivity, see
    // nespad_read_finish(); until then the counts are scaled or garbage.
    if (mouse_pulses[padnum] > 0 &&
        (mouse_speed[padnum] == 0 || mouse_pulses[padnum] >= NESPAD_MOUSE_MAX_PULSES))
    {
      m.dx += nespad_mouse_axis(raw >> 24);          // clocks 25-32, 1 = left
      m.dy += nespad_mouse_axis((raw >> 16) & 0xFF); // clocks 17-24, 1 = up
    }
    return 0;
  }
  if (nespad_padtype[padnum] == NESPAD_TYPE_MOUSE)
  {
    nespad_mouse[padnum].buttons = 0;
    if (++mouse_misses[padnum] < NESPAD_MOUSE_MISSES)
    {
      return 0;
    }
    nespad_padtype[padnum] = NESPAD_TYPE_UNKNOWN; // unplugged: let the pad tests below decide
    nespad_mouse[padnum] = {};
  }
#endif
  // NES controller: the 4021's serial input is grounded, so clocks 9-16
  // read low on the wire = 1 after inversion. A SNES controller drives the
  // 4 ID bits (13-16) high = 0 after inversion, so they can never all be
  // set. Disconnected port reads high via pull-up = all zeros.
  if ((raw & 0xF000) == 0xF000)
  {
    nespad_padtype[padnum] = NESPAD_TYPE_NES;
    raw &= 0x00FF; // NES pad: keep the 8 real buttons
  }
  else if ((raw & 0x30000) == 0x30000 || (raw & 0x0F00))
  {
    // An official SNES pad pulls the line low after its 16 bits (as ares and
    // Mesen2 model it), so clocks 17-18 read 1 even while it is idle, where an
    // empty port and the 8-bit SNES->NES adapter cable leave the line high.
    // Pads that do not, are recognised by A, X, L or R being down: only a SNES
    // pad has those. Sticky, since without that an idle pad looks like an empty
    // port, whose first B press would otherwise read as NES A.
    nespad_padtype[padnum] = NESPAD_TYPE_SNES;
  }
  else if (nespad_padtype[padnum] == NESPAD_TYPE_NES)
  {
    nespad_padtype[padnum] = NESPAD_TYPE_UNKNOWN; // ID nibble gone: no longer a NES pad
  }
  // All eight buttons at once is a fault, not a press: DATA shorted to ground, a pad without
  // power or latch. Read as nothing pressed, or the other pad is blocked too (the menus look
  // for new presses in both pads together). nespad_raw_ext[] keeps what came in.
  if ((raw & 0x00FF) == 0x00FF)
  {
    return 0;
  }
  return (uint16_t)(raw & 0x0FFF); // SNES pad: strip the ID bits
}

void nespad_read_finish(void)
{
  if (!read_pending)
    return;
  read_pending = false;
  nespad_states_ext[0] = nespad_decode(0);
  nespad_states_ext[1] = second_pad ? nespad_decode(1) : 0;
  read_done_us = time_us_32();
#if NESPAD_LOG
  {
    const uint32_t now = read_done_us;
    if (now - log_window_us > 1000000u)
      log_window_us = now, log_lines = 0;
    const uint32_t tail = ((NESPAD_READ_BITS >= 32) ? 0xFFFFFFFFu : ((1u << NESPAD_READ_BITS) - 1)) & ~0xFFu;
    for (int i = 0; i < (second_pad ? 2 : 1); i++)
    {
      log_reads[i]++;
      if (nespad_padtype[i] == NESPAD_TYPE_NES && (raw_full[i] & 0xFFu) != 0xFFu && (raw_full[i] & tail) != tail)
        log_tailbad[i]++;
      if (raw_full[i] != log_last[i])
      {
        log_changes[i]++;
        if (log_lines < 40)
        {
          log_lines++;
          // raw: 1 = the line read low (pressed); bits 0-7 A B SEL STA UP DN LT RT, then the tail
          printf("PAD%d raw=%05lx btn=%02x type=%d t=%lu\n", i + 1, (unsigned long)raw_full[i],
                 (unsigned)nespad_states[i], (int)nespad_padtype[i], (unsigned long)(now / 1000));
        }
        log_last[i] = raw_full[i];
      }
    }
    if (now - log_summary_us > 5000000u)
    {
      log_summary_us = now;
      for (int i = 0; i < (second_pad ? 2 : 1); i++)
        printf("PAD%d summary: reads=%lu changes=%lu tail_errors=%lu type=%d\n", i + 1, (unsigned long)log_reads[i],
               (unsigned long)log_changes[i], (unsigned long)log_tailbad[i], (int)nespad_padtype[i]);
    }
  }
#endif
  nespad_states[0] = (uint8_t)nespad_states_ext[0];
  nespad_states[1] = (uint8_t)nespad_states_ext[1];
#if NESPAD_SNES_MOUSE
  // A fresh mouse gets at least one sensitivity pulse, because some revisions
  // report garbage until their sensitivity has been changed once, and then
  // pulses until it reports 0: linear counts, one per step of the sensor. A
  // clone that cannot be switched (Hyperkin) always reports 0 and gets its one
  // pulse. Only between reads, see the pulse.
  for (int i = 0; i < (second_pad ? 2 : 1); i++)
  {
    if (nespad_padtype[i] == NESPAD_TYPE_MOUSE && mouse_misses[i] == 0 &&
        mouse_pulses[i] < NESPAD_MOUSE_MAX_PULSES && (mouse_pulses[i] == 0 || mouse_speed[i] != 0))
    {
      nespad_mouse_speed_pulse(i);
      mouse_pulses[i]++;
    }
  }
#endif
}

// PULTS PĀRBAUDE's signal check: three reads back to back (under 1 ms), and per port a count of
// the reads no finger can make: the middle one differs from the two around it while those two
// agree (a glitch on the cable), or a pad that sends the NES order has a tail that is not all
// ones (after its 8 buttons the shift register's grounded serial input: bits 8 on read low).
// Only the pad test calls it; nothing in a game pays for it.
void nespad_check_signal(uint16_t errors[2])
{
  uint32_t r[3][2];
  for (int k = 0; k < 3; k++)
  {
    nespad_read_start();
    nespad_read_finish();
    r[k][0] = raw_full[0];
    r[k][1] = second_pad ? raw_full[1] : 0;
  }
  const uint32_t tail = ((NESPAD_READ_BITS >= 32) ? 0xFFFFFFFFu : ((1u << NESPAD_READ_BITS) - 1)) & ~0xFFu;
  for (int i = 0; i < (second_pad ? 2 : 1); i++)
  {
    int bad = 0;
    if (r[0][i] == r[2][i] && r[1][i] != r[0][i])
      bad++;
#if defined(RIGA8_BOARD)
    if (i == 1)
    {
      for (int k = 0; k < 3; ++k)
        if (!r8ValidPad(r[k][i])) bad++;
    }
    else
#endif
    if (nespad_padtype[i] == NESPAD_TYPE_NES)
      for (int k = 0; k < 3; k++)
        if ((r[k][i] & 0xFFu) != 0xFFu && (r[k][i] & tail) != tail)
          bad++;
    if (bad && errors[i] < 999)
      errors[i] = (uint16_t)(errors[i] + bad > 999 ? 999 : errors[i] + bad);
  }
}
