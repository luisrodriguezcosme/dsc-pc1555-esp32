# DIY zone reader — replicating Konnected with your own ESP32

**This is now the active path.** `panel-bringup.md` concluded on 2026-09-14 that the
PC1555's CPU does not execute firmware (see "Final test session"). The panel is retired
as a controller and this design replaces it.

---

## This installation, concretely (design review 2026-09-14)

The generic design below, specialized to what the bring-up actually proved:

### Zone → pin map

| Zone | Label (from keypad card) | GPIO | Notes |
|---|---|---|---|
| 1 | Front Door / Rear Door | 32 | Two contacts, one loop |
| 2 | Master Bedroom | 33 | |
| 3 | 2nd Floor | 34 | Input-only pin — fine |
| 4 | Rear Windows | 35 | Input-only pin — fine |
| 5 | Front Windows | 36 | `SENSOR_VP` — see WiFi note in step 3 |
| — | spare | 39 | Unwired, available |

> **Reviewed 2026-12-26: see [`design-review.md`](design-review.md)** for what changed
> here and why, and for the five bench checks to do before soldering.

**All five zones are passive contacts — this system has no PIRs** (AUX was found
empty). The 12 V-for-motion-detectors requirement in step 4 does not apply here; skip
the 12 V adapter entirely.

![Full hookup for this install: five named zone loops, each through its own 5.6k/15k/10k/0.1µF divider stage with a surge diode, into GPIO 32/33/34/35/36 on ADC1; GPIO 39 spare; one common ground](img/diy-install.svg)

### Perfboard placement

Component-side layout on the 7×9 cm board from the ELEGOO kit: terminal blocks on the
left edge, four parts per zone, ESP32 on female headers on the right so it lifts off
for flashing. **Count your ESP32's pins first.** The bring-up notes (labels `D18`,
`D19`, `3V3`, `VIN`; 52×29 mm) point to a 30-pin board:

![Perfboard placement for a 30-pin ESP32: six terminal blocks down the left edge, four parallel parts per zone (10k, 5.6k, 15k, P6KE15A), a ground rail, and the ESP32 on headers at the right](img/diy-perfboard-layout.svg)

If yours has 38 pins, use [the 38-pin drawing](img/diy-perfboard-layout-38pin.svg)
instead: the pin order is different, and 3.3 V is on the other side.

Check two more things against the real parts: the board should have at least 31 × 26
holes, and the two header rows should be 9 or 10 holes apart. Both drawings come from
`hardware/perfboard.py`, which checks every joint against the circuit in step 2. Change
the script, not the drawings.

### Where the wires land

The loops move **off** the panel's `Z1–Z5`/`COM` terminals entirely — the panel keeps
only AC, battery, and AUX+/AUX−. Its zone inputs have their own internal pull-up
network which, even with the CPU dead, still loads the loop and would shift the divider
voltages; a loop gets exactly one owner. Per zone: label the pair at the panel terminal
(the position is the zone map), unscrew it, land one conductor on that zone's divider
node at the perfboard screw terminal and the other on the perfboard ground rail. The
house wiring never leaves the cabinet — the perfboard mounts beside the panel, and its
ground rail ties to buck − / AUX−. Zone 1's two series contacts arrive as one pair like
any other zone. (Panel `COM` is electrically the same node as AUX−, but land returns on
the perfboard anyway — keep all sensing in one place.)

**The EOL resistors are spliced at the panel end of the loops** (confirmed by photo
2026-09-14: axial resistors under the crimp caps on the zone pairs). **Do not remove
them** — they are part of the loop, and the divider's three states depend on them:
without one, a closed loop reads 0 Ω and the reader calls it a tamper forever, unless that
zone is entered as `0`. Land
each resistor pigtail in the screw terminal in series, exactly as spliced today. They
are separate from the perfboard's own divider resistors. Panel-end EOL placement also
means the tamper state only supervises the splice-to-board stretch, not the in-wall
run: **two in-wall wires shorted together read as "closed" for good**, on any door in
that loop. Moving each resistor to the contact at the far end fixes that, whenever a
contact is easy to reach. Read the actual value during Stage 1b and enter it in
`src/zones.cpp`.

### Power: the dead panel as the supply

The panel's supply is proven good (13.6 V). Use it:

```
Panel AUX+ ──► F1 500 mA ──► D1 1N5819 ──► LM2596 buck (SET TO 5.0 V FIRST) ──► ESP32 VIN
Panel AUX− ──► buck GND ──► ESP32 GND
```

Meter AUX+ to AUX− first (expect ~13.6 V, same rail as the Keybus RED that was
measured). The ESP32 draws up to 240 mA at 3.3 V on WiFi transmit, which is about
0.12 A at AUX, well inside the 550 mA rating. F1 is the smallest slow-blow you have at or
above 500 mA. D1 blocks a reversed connection. On the perfboard, D6 (P6KE6.8A) clamps
the 5 V rail if the buck ever fails or its trimmer drifts, and C6 steadies it.

**Battery backup is not proven yet.** Nobody has watched the panel charge the CA1240 or
carry AUX with the AC out, and the panel's processor, which may have a part in both, is
dead. Do the battery test in `design-review.md` before counting on it. (The router
won't ride through a power cut either, unless it has its own UPS.)

**Disconnect both keypads.** They no longer do anything, and they draw from the same
supply and battery.

**Never have USB and VIN connected together.** Espressif allows one supply at a time.
Lift the ESP32 off its headers to flash it.

**WiFi and the cabinet:** a closed steel cabinet can block the signal. Check the WiFi
figure on the web page with the door shut before you mount anything for good. If it is
below −75 dBm, move the board into a plastic box beside the cabinet.

![Power tree for this install: transformer into the retired PC1555, AUX+ 13.6 V through a fuse, a diode and the LM2596 buck set to 5.0 V into the ESP32 VIN; optional phase-2 siren fed from BAT+ through a 2 A fuse to the relay COM, NO switching the siren; one common ground](img/diy-power-panel.svg)

(The generic power diagram in step 4, with the 12 V adapter and PIRs, does not apply
to this house — this one replaces it.)

### Unverified design input — do this first

**Stage 1b (zone loop resistance) was never actually run.** The circuit below assumes
DSC-standard 5.6 kΩ EOL resistors; nothing has confirmed that. Before
building anything: panel fully powered down, meter each loop at the panel end (P3,
20 kΩ range), record the closed value and verify it goes `OL` (or jumps) when the
door opens. The measurement log template in `panel-bringup.md` has a table for it.
Put each closed reading, in ohms, in that zone's row of the table in `src/zones.cpp`;
the limits are worked out from it. A loop that reads ~0 Ω closed has no EOL resistor:
enter `0`, and the same circuit reads it as a plain open/closed contact.

### Siren (optional, phase 2)

The PC1555 AUX output is rated ~550 mA; a siren pulls 0.5–1 A. If the bell is ever
reconnected, feed the relay's 12 V side **from the battery terminals through an inline
2 A slow-blow fuse** (a 1 A fuse would sit right at the siren's own draw), not from AUX.
Set the relay module to **high-level trigger** and add 10 kΩ from its IN to ground, so
it stays off while the ESP32 boots; a 3.3 V pin may not fully switch off a 5 V low-level
input. Test it with the siren disconnected. There is no siren firmware yet. The panel's own BELL output is CPU-driven and therefore dead.

### Firmware: decided — the repo's own targets, adapted

The `serial` and `web` targets now read the zone loops directly (`include/zones.h`,
`src/zones.cpp`, `src/zone_serial.cpp`, `src/zone_web.cpp`), keeping the repo's
no-broker, no-HA, self-hosted goal. Each zone's EOL value lives in the table in
`src/zones.cpp`, and the thresholds follow from it (`include/zone_logic.h`). Step 6 below (ESPHome/Konnected) remains the
alternative if Home Assistant enters the picture later — the hardware is identical.

### Parts list — this build

Already owned (Keybus build + this week): ESP32-WROOM ✓ · LM2596 buck (unopened) ✓ ·
resistor kit with 5.6 k / 15 k / 10 k ✓ · hookup wire ✓ · panel PSU + CA1240 battery ✓ ·
the tap's 33 k/10 k resistors free up for reuse.

To buy:

| Item | Qty | Approx | Needed when |
|---|---|---|---|
| 0.1 µF ceramic capacitors | 5 (+1 spare) | DYWISHKEY 24-value 720 pc kit — [B07QGDGGZV](https://www.amazon.com/dp/B07QGDGGZV) | Build |
| Screw terminal blocks, 2-pos, 5.08 mm pitch (interlocking) | 10-pack | Envistia Mall — [B07P5T3D4Q](https://www.amazon.com/dp/B07P5T3D4Q) | Build — 5 zones + power in + spare; 5.08 mm fits every other perfboard hole |
| Perfboard | 1 | already owned — ELEGOO kit from `wiring.md` BOM | Build |
| P6KE15A surge diodes, one-way (not the `CA` type) | 5 | ~$5 | Build: one per zone |
| P6KE6.8A surge diode, one-way | 1 | ~$1 | Build: 5 V rail |
| 1N5819 diode | 1 | ~$1 | Build: AUX feed |
| 100 µF 16 V electrolytic | 1 | ~$1 | Build: 5 V rail |
| Inline fuse holder + 500 mA slow-blow fuse | 1 | holder from the pack below | Build: AUX feed |
| Female headers, 2.54 mm, to match your ESP32 (2×15 or 2×19) | 1 pair | check the ELEGOO kit first | Build |
| Opto-isolated relay module, 5 V coil | 1 | HiLetgo 2 pcs 1-channel — [B00LW15A4W](https://www.amazon.com/dp/B00LW15A4W) | Phase 2 (siren) |
| Inline fuse holder + 2 A slow-blow fuse | 1 | SIM&NAT 14 AWG 10-pack w/ fuse assortment — [B07FQCBSJ5](https://www.amazon.com/dp/B07FQCBSJ5) | Phase 2 (siren) |

Picks verified on Amazon 2026-09-14; prices move — reverify at checkout, per the
`wiring.md` convention.

**Total: roughly $25–30 now; about $35 with the siren phase** (the added parts are estimates, not
looked-up prices). The 12 V adapter in the generic
list below is not needed for this installation.

---

**Generic design follows** — kept as written, for the math and the reasoning. Where it
conflicts with the section above, the section above wins (it knows this house).

Konnected is, at bottom, an ESP32 running ESPHome with input conditioning on the front.
You can build the same thing from parts you're already buying.

---

## The constraint that decides everything

**You cannot read the zone loops while a working panel is also reading them.**

Adding your own pull-up resistor changes the loop resistance the panel measures, and
the panel will report zone faults. There is no clever way around this — it's one
circuit and two things trying to sense it.

So:

| Approach | Invasiveness | Panel keeps working? |
|---|---|---|
| Keybus interface (`wiring.md`) | Read-only tap, high impedance | **Yes** |
| Zone loop reading (this doc) | You own the loop | No — replaces the panel |

It's either/or, per zone. That's why this is plan B.

---

## Step 1 — Characterize your loops first

Do the zone-loop measurements in `panel-bringup.md` (**Stage 1b**) before building
anything. The design below assumes DSC's standard **5.6 kΩ** end-of-line resistor. If
your installer used a different value, or none, the resistor values and thresholds
change — and you need real numbers, not assumptions.

Write down what each zone measures. The circuit is designed around that number.

---

## Step 2 — The per-zone circuit

For a loop with a **5.6 kΩ** EOL resistor:

![Per-zone circuit: 3.3 V through R1 5.6k to a sense node; R3 10k from the node to the ADC pin with C1 0.1 µF to ground on the ADC side; R2 15k from the node to ground; a P6KE15A surge diode from the node to ground; the zone loop with its EOL resistor also from the node to ground](img/diy-zone-circuit.svg)

- **R1 (5.6 k)** is the pull-up. Matching it to the EOL value puts the "normal" reading
  near mid-scale.
- **R2 (15 k)** is there to hold the open-circuit voltage inside the ESP32 ADC's usable
  range. Without it, an open loop sits at 3.3 V, which is above where the ADC stays
  linear. This resistor is the difference between a design that works and one that
  reads erratically at the top of the scale.
- **The P6KE15A** takes the surges that long wiring picks up from lightning and motors.
  It clamps the wire at 21.2 V or less. It stays off at 13.6 V, so a slip that touches a
  zone terminal to AUX+ doesn't burn it out. Its band faces the zone wire.
- **R3 (10 k)** limits what gets past that into the pin: (21.2 − 3.6) / 10 k = 1.8 mA. With
  the original 1 k and no diode, the same 13.6 V slip alone would push 10 mA into it.
- **C1 (0.1 µF)** holds the voltage steady while the ADC samples. It does not remove 60 Hz
  hum (the corner is about 113 Hz); the firmware does that by averaging three full cycles.

### What you'll read

| Loop state | Voltage at the ADC pin | Meaning |
|---|---|---|
| Short circuit | ~0.00 V | Tamper — wire shorted |
| 5.6 kΩ, contacts closed | ~1.39 V | **Normal** — door shut, no motion |
| Open circuit | ~2.40 V | Zone triggered, or a broken wire |

Suggested thresholds, with comfortable margins:

- below **0.7 V** → short / tamper
- **0.9 V to 1.9 V** → normal
- above **2.0 V** → open / triggered
- anything in between for a second → **fault**, because no healthy loop reads there

**If your EOL is a different value**, enter it in `src/zones.cpp`. No parts change: the
same circuit separates the three states for anything from 1 kΩ to 10 kΩ, with 1%
resistors, a 5% EOL and the ADC's ±60 mV error (`tests/host/run.sh` checks this).

**If there is no EOL resistor** (loop reads ~0 Ω closed), enter `0`. The same circuit
then reads a plain contact: closed or open, with no short detection.

---

## Step 3 — Pin assignments

**You must use ADC1 pins.** ESP32's ADC2 is claimed by the WiFi driver — analog reads
on those pins fail silently whenever WiFi is active. This is a genuine trap that costs
people a weekend.

Usable ADC1 pins on a standard ESP32-WROOM dev board:

| Zone | GPIO | Note |
|---|---|---|
| 1 | 32 | |
| 2 | 33 | |
| 3 | 34 | Input-only — fine here |
| 4 | 35 | Input-only — fine here |
| 5 | 36 | Also labelled `SENSOR_VP` / `VP` |
| 6 | 39 | Also labelled `SENSOR_VN` / `VN` |

> **GPIO 36 and 39 are pulled low for about 80 ns whenever the ADC powers up**
> ([ESP32 erratum 3.11](https://docs.espressif.com/projects/esp-chip-errata/en/latest/esp32/03-errata-description/esp32/gpio-inputs-pulled-down.html)).
> Zone 5 is on GPIO 36, so the firmware calls `adc_power_acquire()` once, which is
> Espressif's workaround, and `WiFi.setSleep(false)`. In ESPHome, use
> `wifi: power_save_mode: none`.

That's **exactly six analog channels for exactly six onboard zones.** No expander
needed. (GPIO 37 and 38 are also ADC1 but are not broken out on most boards.)

For **digital outputs** — the siren relay — ADC2 pins are perfectly fine, since the
conflict only affects analog reads. Use **GPIO 25, 26, 27** or **13**. Avoid GPIO
**0, 2, 12, 15**: they toggle during boot and would pulse your siren on every reset.

---

## Step 4 — Power

The DSC board was doing more for you than reading zones. Removing it means supplying
12 V yourself, because **PIR motion detectors are 12 V devices.**

![Power tree: the 12 V adapter feeds the PIRs directly, the LM2596 buck (set to 5.0 V) for the ESP32, and the siren relay's common contact; every ground is tied together](img/diy-power-siren.svg)

> ⚠️ **Set the LM2596 to 5.0 V with your multimeter (P1) before connecting the ESP32.**
> Many of these modules ship at 12 V out of the box and will destroy the board
> instantly.

A common ground across everything is not optional — every zone measurement references
it.

You can reuse the existing 16.5 VAC transformer only by adding a bridge rectifier and
smoothing capacitor first, since it outputs AC. Not worth the effort: a 12 V DC
adapter costs about $10 and removes a whole class of problem.

---

## Step 5 — Siren output

If you want the bell to sound, you need something that can switch real current — a
siren pulls 500 mA to 1 A. **The 2N3904 in the Keybus parts list is nowhere near
adequate** (it's rated 200 mA, and it's there for signalling, not load switching).

Use an **opto-isolated relay module** with a 5 V coil, about $5 — wiring is in the
power-tree diagram above (step 4): GPIO 26 → IN, ESP32 5V → VCC, ESP32 GND → GND on
the control side; 12 V adapter + → COM, NO → siren +, siren − → ground on the
switched side.

A logic-level N-channel MOSFET (IRLZ44N or similar) also works and is quieter, but the
relay module is one part with screw terminals and no gate-drive subtleties.

---

## Step 6 — Firmware

**Start from Konnected's own firmware, not from scratch.** Their ESPHome configuration
is open source and actively maintained, which means it's already correct about the
things that are easy to get wrong. Search for the `konnected-esphome` repository.

If you'd rather write your own, the shape is this — one analog sensor per zone plus a
template binary sensor that applies your thresholds:

```yaml
esphome:
  name: alarm-zones

esp32:
  board: esp32dev

wifi:
  ssid: !secret wifi_ssid
  password: !secret wifi_password

logger:
api:
ota:
  - platform: esphome

sensor:
  - platform: adc
    pin: GPIO32
    id: z1_volts
    name: "Zone 1 voltage"
    attenuation: 11db
    update_interval: 500ms
    internal: true

binary_sensor:
  - platform: template
    name: "Zone 1 - Front Door"
    device_class: door
    lambda: |-
      return id(z1_volts).state > 2.0;

  - platform: template
    name: "Zone 1 Tamper"
    device_class: problem
    lambda: |-
      return id(z1_volts).state < 0.7;
```

Repeat the pair for each zone, changing the pin and name.

> ESPHome's configuration schema changes between releases — the `ota:` block became a
> platform list in 2024, for instance, and `api:` now generally wants an encryption
> key. **Treat the above as the shape of the answer, not copy-paste-ready**, and check
> it against current ESPHome docs. This is another argument for forking Konnected's
> maintained config instead.

Once it's running, each zone appears in Home Assistant as an entity. Arming, entry and
exit delays, and notifications come from Home Assistant's own
`alarm_control_panel` integration rather than from any panel.

---

## What you give up

Be clear-eyed about this before committing:

| Lost | Detail |
|---|---|
| **The keypad** | The PC5508ZT is a Keybus device. Without a DSC panel it is inert — no adapter exists. Arming moves to your phone or a Home Assistant dashboard. |
| **Battery backup** | With a separate adapter, a power cut means the system is down. In this install the panel may carry it; see the battery test in `design-review.md`. |
| **Standalone operation** | Arming logic lives in Home Assistant. If HA is down or the network drops, there is no alarm. |
| **Entry / exit delays** | Reimplemented in HA automations rather than panel firmware. |
| **Any listing or monitoring** | No UL listing, no supervised communications, no central station path. |

The keypad loss is the one people underestimate. Konnected has exactly the same
limitation — it isn't a shortcoming of doing it yourself.

---

## Parts beyond the Keybus build

You're already buying the ESP32, resistor kit, perfboard, hookup wire and buck
converter for the Keybus version. Those all carry over unchanged. The delta:

| Item | Qty | Approx |
|---|---|---|
| 12 V DC adapter, 1.5–2 A | 1 | ~$10 |
| Opto-isolated relay module, 5 V coil | 1 | ~$5 |
| 15 kΩ resistors | 6 | in the kit |
| 5.6 kΩ resistors | 6 | in the kit — **check the kit has this value** |
| 10 kΩ resistors | 6 | in the kit |
| 0.1 µF ceramic capacitors | 6 | ~$6 for an assortment |
| Screw terminal blocks for the perfboard | ~4 | ~$8 |

Roughly **$25–30** on top of the Keybus build — which is the real argument for this
path over buying a discontinued DSC board at $230.
