/***************************************************************************
 * RP2350 board support: implementation of the hooks in Board_RP2350.h.
 * Everything here compiles only for the RP2350 build.
 ***************************************************************************/
#ifdef USE_RP2350

// The real Arduino functions; the parentheses stop the hook macros expanding.
#define REAL_PIN_MODE(p, m)      (pinMode)((p), (m))
#define REAL_DIGITAL_WRITE(p, v) (digitalWrite)((p), (v))

static Adafruit_NeoPixel rpPixel(1, RP_PIN_NEOPIXEL, NEO_GRB + NEO_KHZ800);

static uint8_t  rpVirtualLeds = 0;       // bit i = original LED i is on
static uint8_t  rpRenderedLeds = 0xFF;   // what the NeoPixel currently shows
static uint8_t  rpRenderedMode = 0xFF;
static bool     rpRenderedFault = false;
volatile bool rpCore0Ready = false;
static uint32_t rpLastRenderMs = 0;

// Mode colours (spec 6.9). Index = memory[MEM_MODE].
static const uint8_t rpModeColours[7][3] = {
  {255,   0,   0},  // 0 LSDJ Slave Sync: red
  {255, 100,   0},  // 1 LSDJ Master Sync: orange
  {255, 220,   0},  // 2 LSDJ Keyboard: yellow
  {  0, 255,   0},  // 3 Nanoloop: green
  {  0, 220, 255},  // 4 mGB: cyan
  {  0,  40, 255},  // 5 LSDJ MIDI Map: blue
  {255,   0, 255},  // 6 LSDJ MIDI Out: magenta
};

// Brightness out of 255. Kept low for the USB power budget (spec 4.2).
#ifndef RP_PIXEL_IDLE_LEVEL
#define RP_PIXEL_IDLE_LEVEL   12
#endif
#ifndef RP_PIXEL_ACTIVE_LEVEL
#define RP_PIXEL_ACTIVE_LEVEL 64
#endif

static void rpRender(bool force)
{
  const uint8_t mode = memory[MEM_MODE] < 7 ? memory[MEM_MODE] : 0;
  const bool fault = rpHostFault;
  if (!force && rpVirtualLeds == rpRenderedLeds && mode == rpRenderedMode && fault == rpRenderedFault) return;
  const uint32_t now = millis();
  if (!force && (now - rpLastRenderMs) < 10) return;   // at most every 10 ms

  if (fault) {
    // USB host port power fault (spec 6.7): steady red, whatever the mode.
    rpPixel.setPixelColor(0, RP_PIXEL_ACTIVE_LEVEL, 0, 0);
  } else {
    const uint16_t level = rpVirtualLeds ? RP_PIXEL_ACTIVE_LEVEL : RP_PIXEL_IDLE_LEVEL;
    const uint8_t *c = rpModeColours[mode];
    rpPixel.setPixelColor(0, (c[0] * level) / 255, (c[1] * level) / 255, (c[2] * level) / 255);
  }
  rpPixel.show();

  rpRenderedLeds = rpVirtualLeds;
  rpRenderedMode = mode;
  rpRenderedFault = fault;
  rpLastRenderMs = now;
}

void boardInit()
{
  // Clock-direction pin first: LOW = Game Boy drives (safe default, spec 4.6).
  REAL_DIGITAL_WRITE(RP_PIN_GB_CLK_DIR, LOW);
  REAL_PIN_MODE(RP_PIN_GB_CLK_DIR, OUTPUT);

  // USB host port power stays off until the host stack exists (phase 3).
  REAL_DIGITAL_WRITE(RP_PIN_HOST_EN, LOW);
  REAL_PIN_MODE(RP_PIN_HOST_EN, OUTPUT);
  REAL_PIN_MODE(RP_PIN_HOST_FAULT, INPUT_PULLUP);

  // Data to the Game Boy idles low, as on the AVR builds.
  REAL_DIGITAL_WRITE(RP_PIN_GB_OUT, LOW);
  REAL_PIN_MODE(RP_PIN_GB_OUT, OUTPUT);

  rpPixel.begin();          // claims a PIO0 state machine (PIO-USB takes a free block)
  rpPixel.clear();
  rpPixel.show();

#if RP_DEBUG
  Serial.begin(115200);     // USB serial (CDC) for bring-up diagnostics
#endif
  rpCore0Ready = true;      // core1 may now start the USB host and power the port
}

void boardPinMode(int pin, int mode)
{
  if (pin < 0 || pin >= RP_VLED_BASE) return;      // not fitted, or virtual LED: nothing to configure

  if (pin == RP_PIN_GB_CLOCK) {
    if (mode == OUTPUT) {
      // Leaving "Game Boy drives the clock": drive the idle level (HIGH)
      // before turning the shifter around, so both sides agree (spec 6.4).
      REAL_DIGITAL_WRITE(RP_PIN_GB_CLOCK, HIGH);
      REAL_PIN_MODE(RP_PIN_GB_CLOCK, OUTPUT);
      REAL_DIGITAL_WRITE(RP_PIN_GB_CLK_DIR, HIGH);
    } else {
      // Entering LSDJ Master Sync: release the pin first, then let the
      // Game Boy drive through the shifter.
      REAL_PIN_MODE(RP_PIN_GB_CLOCK, INPUT_PULLUP);
      REAL_DIGITAL_WRITE(RP_PIN_GB_CLK_DIR, LOW);
    }
    return;
  }

  REAL_PIN_MODE(pin, (PinMode)mode);
}

void boardDigitalWrite(int pin, int value)
{
  if (pin >= RP_VLED_BASE && pin < RP_VLED_BASE + RP_VLED_COUNT) {
    const uint8_t bit = 1u << (pin - RP_VLED_BASE);
    if (value) rpVirtualLeds |= bit; else rpVirtualLeds &= ~bit;
    rpRender(false);
    return;
  }
  if (pin < 0) return;                             // not fitted (e.g. no status LED on the Zero)
  REAL_DIGITAL_WRITE(pin, (PinStatus)value);
}

// Called from setMode(), which every mode runs when it is idle, so the
// NeoPixel catches up with the final LED state after rate-limited writes.
void boardLedsService()
{
  rpRender(false);
#if RP_DEBUG
  rpDebugService();
#endif
}

#endif // USE_RP2350
