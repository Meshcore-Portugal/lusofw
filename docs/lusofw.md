# How lusofw differs from MeshCore

This page lists every behaviour change lusofw makes on top of upstream MeshCore. The [README](../README.md#differences-from-upstream) has the summary tables; each section here explains one row. A PR that changes one of these behaviours updates this page and the README tables too.

Unless stated otherwise, a change applies to the repeater firmware only. Companion, room server and sensor firmware keep upstream behaviour except where a section says so.

Most features sit behind a `LUSOFW_*` build flag in `platformio.ini`. Turning a flag off restores the upstream code path.

## Defaults migration

Build flag: none (always on for repeaters). Code: `src/lusofw/Defaults.cpp`.

The repeater stores the firmware version it last booted in `/lusofw`. When the running version differs (including the first boot after flashing), it rewrites some preferences, saves them, stamps the new version and reboots once.

These seven settings are reset on every version change. Values you set with the CLI are lost on each upgrade:

| Setting | Value after upgrade |
|---|---|
| `advert.interval` | `0` (off) |
| `flood.advert.interval` | `23` |
| `loop.detect` | `moderate` |
| `advert.loc.policy` | `prefs` |
| `path.hash.mode` | `2` (3-byte hashes) |
| `flood.max` | `32` |
| `flood.max.advert` | `6` |

At every boot, `txdelay`, `rxdelay` and `direct.txdelay` are set from the [stored tier](#repeater-tiers).

These are one-shot migrations. They run once, when upgrading from an older version or on a fresh install:

| From version older than | Change |
|---|---|
| 2026.7.1 | `af` set to `1.0`. |
| 2026.9.1-rc4 | `radio_manual` latch inferred: set if `af` is not 1.0 or `tx` is not the board default. |
| 2026.9.1 | RX boosted gain turned on (SX1262/SX1268). The legacy `#portugal` region is removed. |
| 2026.11.1-rc5 | `cad` turned off. `int.thresh` set to `auto` (255), replacing any saved value. `agc.reset.interval` set to `0` on SX1262 boards (see [AGC reset](#agc-reset)). |

The companion firmware does not store its version in `/lusofw`, but it applies the radio changes of the 2026.11.1-rc5 row once, the first time it loads older prefs. The same step sets `path.hash.mode` to `1` (2-byte hashes). The code is `migrateRadioDefaults()` in `src/helpers/CompanionNodePrefs.h`. It then saves `int_thr_mig:2` in the prefs, so values you set later stay. The other settings in the tables above do not change on a companion.

## Repeater tiers

Build flag: none. Code: `src/lusofw/RepeaterRole.h`, applied at boot by `src/lusofw/Defaults.cpp`. CLI: `set tier <0-3>`, `get tier`.

A tier sets the three retransmit delay factors in one go. Higher sites wait longer, so lower nodes nearby get the first chance to relay.

| Tier | Site | `direct.txdelay` | `rxdelay` | `txdelay` |
|---|---|---|---|---|
| 0 | Backbone, peaks, towers | 2.0 | 3.0 | 2.0 |
| 1 | Regional, high ground | 1.0 | 3.0 | 1.5 |
| 2 | Local rooftop | 0.4 | 3.0 | 0.8 |
| 3 | Personal, indoor | 0.1 | 3.0 | 0.3 |
| upstream | | 0.3 | 0.0 | 0.5 |

A node with no stored tier gets tier 3 at boot, after the defaults migration, so fresh installs run the tier 3 delays. A node that already has a tier keeps it. Nodes installed fresh on an older build may report tier 3 while running the upstream delays. They are corrected automatically at boot, according to the stored tier.

## Automatic regions

Build flag: `LUSOFW_AUTO_REGIONS`. Code: `src/lusofw/AutoRegions.cpp`, polygons in `src/lusofw/regions/`.

STM32WL boards do not have this feature, because the polygons do not fit in their flash. On those repeaters, create the regions yourself and set the legal limits with `set tx` and `set dutycycle`. The defaults are the board's `LORA_TX_POWER` and a 50% duty cycle.

The repeater works out its regions and creates them in the region map with no manual setup. It tries, in order:

1. The coordinates set with `set lat` / `set lon`, if non-zero and `advert.loc.policy` is not `none`. These are matched against district and macro-region polygons.
2. The first two letters of the node name, case-insensitive, for example `AV` for Aveiro, `BR` for Braga. This gives one district and one macro region.
3. The build-time `ADVERT_LAT` / `ADVERT_LON`, used for radio regulation only. No regions are created.

A match in Portugal creates `#europe`, `#pt`, the district and macro region, plus `#pt-433` or `#pt-868` from the current frequency. Regions you created yourself are never touched. Only Portugal is compiled in; Spain and Brazil tables exist but are disabled in `AutoRegions.cpp`.

Hardware GPS is not used, even on the ThinkNode M4, the only repeater build that still includes it.

Regions are re-evaluated when you change the name, coordinates, location policy or frequency.

### Radio regulation

When the node is located in Europe, AutoRegions also sets TX power and duty cycle:

| Frequency | TX power cap |
|---|---|
| 869.40 to 869.65 MHz | 27 dBm |
| 863 to 870 MHz (rest) | 14 dBm |
| 433.05 to 434.79 MHz | 10 dBm |
| other | 10 dBm |

The cap never exceeds the board's `LORA_TX_POWER`. Boards with an external PA subtract its gain first (`LUSOFW_TX_PA_GAIN`, 10 dB on the LilyGo T-Beam 1W). Duty cycle is set to 10% (`af 9`). Outside Europe, or with no location, the board default power and `af 1` (50%) apply.

Running `set tx`, `set af` or `set dutycycle` sets a `radio_manual` latch. From then on AutoRegions leaves power and duty cycle alone. The [duty-cycle window](#duty-cycle-window) enforces the limit.

## Smart adverts

Build flag: `LUSOFW_SMART_ADVERTS`. Code: `src/lusofw/SmartAdverts.h`.

Upstream sends a zero-hop advert every `advert.interval` × 2 minutes and a flood advert every `flood.advert.interval` hours, counted from boot. Repeaters that reboot together stay in step and their adverts collide.

lusofw disables zero-hop adverts. Each repeater hashes its name and the first 4 bytes of its public key into a fixed slot inside a 23-hour window anchored to UTC, with up to ±3 s of jitter. Because the window is 23 hours, the slot moves an hour earlier each day and covers the whole clock over 23 days. The slot changes only when the name or key changes.

`flood.advert.interval` works as an on/off switch here: any value above `0` enables the schedule, `0` disables it. Without a valid clock (before 1 Jan 2026) the window is measured from boot instead.

`tools/next_adverts.js` and `tools/find_advert_name.js` compute slots offline.

## Advert protection

Build flag: `LUSOFW_ADVERT_PROTECT`. Code: `src/lusofw/AdvertProtection.cpp`.

A repeater relays the flood advert of each remote repeater at most once every 12 hours, keyed on public key. Duplicates are still processed locally (contacts, neighbours, time) but not retransmitted. This stops old firmware stuck in a boot loop from flooding the mesh with adverts for hours. The table lives in RAM and resets on reboot.

## Version in adverts

Build flag: `LUSOFW_ADVERT_VERSION`. Code: `src/lusofw/AdvertVersion.h`.

Every node adds a 2-byte marker to its own adverts, in the `feature 2` field (flag `0x40`) that upstream reserves for future use. If upstream gives that field a meaning, turn this flag off.

| Byte on air | Content |
|---|---|
| First | `0x4C` for lusofw, `0x6C` for an official lusofw build. Only `main-release.yaml` sets `LUSOFW_OFFICIAL_BUILD`, so release candidates and local builds send `0x4C` |
| Second | Year mod 4 in bits 7-6, month in bits 5-2, patch minus 1 in bits 1-0. Patch 4 means 4 or later |

`2026.11.1` is `6C AC` in an official build and `4C AC` in any other. The release candidate number is not sent, and 2030 decodes as 2026. Anyone can set the official bit in their own build, so treat it as information, not proof.

```js
// feat2 as returned by meshcore.js 1.12.0 or later
const b = feat2 >> 8;
const isLusofw = feat2 !== null && (feat2 & 0xdf) === 0x4c;
const official = (feat2 & 0x20) !== 0;
const version = `${2026 + (((b >> 6) + 2) & 3)}.${(b >> 2) & 15}.${(b & 3) + 1}`;
```

meshcore.js 1.11.0 and older do not know the field and show the two bytes at the start of the name.

The marker is left out when the name needs the space. That happens above 21 bytes with a location and above 29 without one. A repeater with such a name sends its version without the name instead: the second scheduled flood advert after boot, and every seventh after that, carries type, location and marker only. It replaces the normal advert in that slot, so there is no extra airtime. Companions ignore adverts without a name, so contacts keep the name but miss that one update. Room servers, sensors and companions with long names send no version.

## Mobile repeater filter

Build flag: none.

Flood adverts from repeaters whose public key starts with `0x01` are not forwarded. lusofw treats `0x01` as the marker for mobile repeaters. New repeater keys are regenerated if they start with `0x01`, in addition to upstream's reserved `0x00` and `0xFF`.

## Network time

Build flag: `LUSOFW_NETWORK_TIME`. Code: `src/lusofw/NetTimeSync.cpp`.

The repeater sets its clock from adverts signed by one trusted timekeeper key, compiled into the firmware. An advert is accepted when it is a valid signed advert of type `none`, arrived in fewer than 10 hops, carries a timestamp after 1 Jan 2026, and is newer than the last accepted timestamp. Timestamps more than 365 days ahead of the last accepted one are rejected.

The clock may move forward or backward. Rate limiters re-anchor when the clock steps back, so a correction does not lock out anonymous requests or neighbour discovery.

## Interference threshold auto mode

Build flag: `LUSOFW_RADIO_AUTO_THRESH`. Code: `src/lusofw/InterferenceAuto.h`. Applies to repeater, room server, sensor and companion.

`set int.thresh 255` or `set int.thresh auto` (shown as `auto`) sets the RSSI listen-before-talk threshold to 6 dB above the noise floor. Earlier builds used a table by spreading factor (8 to 16 dB). On the bench the floor jitter is the same at every SF, about 1 dB either side, so the table only made the check less sensitive at high SF. On an idle channel the samples stay within 2 dB of the floor, so 6 dB gave no false busy verdicts on the bench.

Upstream's companion firmware stores `int.thresh` with a default of `0` (off). lusofw applies it and defaults it to `auto`. Repeaters and companions get `auto` once, through the [2026.11.1-rc5 migration](#defaults-migration), which replaces any saved value. Room server and sensor keep upstream's default of `0` but accept `255`.

### Busy-channel timeout

The dispatcher no longer forces a transmission after four seconds of continuous busy verdicts. It records `ERR_EVENT_CAD_TIMEOUT`, restarts that diagnostic timer, and retries after the usual 120–360 ms delay. The packet stays queued until the channel clears or normal queue expiry removes it. A persistently busy or faulty receiver can therefore prevent transmission; the timeout is not a radio recovery mechanism.

Measured with an RTL-SDR on two WSL3 boards at 433.175 MHz. An SF9 companion, with RSSI detection on and CAD off or on, queued an advert while a generator sent a 200-byte SF10 packet (5.48 s on air) whose preamble the companion had missed. The TX start and end of both radios were read from the IQ samples. Before the change, the advert started inside the generator packet in 9/10 trials with each setting, overlapping it by 12–260 ms. With the change, 0/10 with each setting; every advert started 18–490 ms after the generator's TX ended. The earlier serial-timestamp runs had reached the same verdicts (7/10 and 9/10 before, 0/10 and 0/10 after), including six RSSI+CAD trials at 433.375 MHz with live traffic. The patched repeater has not been hardware-validated. CAD defaults and scan parameters are unchanged. The two figures for this run are attached to the pull request that introduced the change.

### Noise floor

The threshold is measured against a noise floor the radio keeps from RSSI samples. Code: `src/helpers/radiolib/RadioLibWrappers.cpp`.

- Samples of `-127` dBm are ignored. The SX1262 returns `-127` from `getRSSI()` for a few ms after `startReceive()` or a transmission, before it has a real measurement. Upstream averages them in, which pulls the floor down by up to 1 dB for the next 2 s window. Readings of `-126` dBm and above count as real, because a quiet narrow-band channel can get that low.
- The busy check reads RSSI three times, 4 ms apart, and declares the channel busy if any read is over the threshold. One read lands in a dip of the interferer often enough that upstream's single read lets a packet through on a channel that is busy. On the bench, with a CW interferer and 12 transmissions per run, free verdicts given within 300 ms of an above-threshold sample went from 3 to 1. The remaining wrong verdicts come from the floor absorbing the interferer, which the median floor fixes.
- The floor is the median of the last 30 window means (one window every 2 s, 60 s total). Upstream uses the latest window mean, so a steady interferer raises the floor and after one window the check no longer sees it. With the median a carrier has to stay on for over 30 s before it moves the floor. The first window after boot or an AGC reset seeds the floor and does not enter the ring, so the AGC settle period does not pin the median low. With an even number of windows the lower of the two middle values wins, so one noisy window right after boot does not raise the floor.
- A change of radio parameters, `tempradio` included, clears the history. On a T114, the floor was right again about 2 s after a `tempradio` change that raised the noise by 9 dB.

Bench result with a T114 repeater at 433.175 MHz and a CW interferer in 3 s bursts, `int.thresh auto`: upstream's floor and the SF table deferred 0 of 12 transmissions at +4 to +10 dB over the floor. The median floor with 6 dB deferred 3 of 3 at +9 to +10 dB and 5 of 6 at +7 dB, with the transmission following the end of the burst, and still 0 of 6 at +4 to +6 dB.

## Temperature recalibration

Build flag: `LUSOFW_TEMP_RECAL` (on by default). Code: `src/lusofw/TempRecal.h`.

`set temp.recal off` turns it off at runtime and `get temp.recal` shows the state. The default is `on`.

Upstream calibrates the radio at boot, on a frequency change and on the `agc.reset.interval` timer, which is off by default. A node outdoors can then run for months on a calibration made at a different temperature.

lusofw reads the MCU temperature once an hour. When it is 5 °C or more away from the value at the last recalibration, a second reading 15 s later confirms it and the radio gets the same reset as `agc.reset.interval`. The reset does a full calibration, image rejection included. It never runs during a transmission or a reception. The reset also restarts the noise floor, which takes up to 60 s to settle again. The idea and the thresholds come from [ZephCore](https://github.com/liquidraver/ZephCore).

- Applies to SX126x, LLCC68 and LR11x0 radios. SX1276 and LR2021 are excluded because their reset does not calibrate.
- Needs an MCU temperature reading, which only nRF52 and ESP32 boards provide. Others keep the upstream behaviour.

## AGC lockup fix

Build flag: `SX126X_REGISTER_PATCH`. `2` clears bits 1 to 7 of register `0x8A3` (lusofw default), `1` sets bit 0 of `0x8B5` (upstream default) and `0` turns the fix off. Code: `applyAgcLockupFix()` in `src/helpers/radiolib/CustomSX1262.h`.

A strong signal near the channel can leave the SX1262 at minimum gain after the signal ends. The RSSI then reads about -78 dBm and the node hears almost nothing until reception restarts. Both registers prevent this. The firmware writes the register at boot and after every AGC reset, because the reset erases it.

The registers differ while the adjacent signal is on. `0x8A3` lets the gain drop, but `0x8B5` tends to hold it near the top step, where the signal overloads the receiver. ST uses `0x8A3` in its own LoRa driver for the STM32WL, which has the same radio.

We measured this on a T114 and a ProMicro joined by a cable with a 40 dB attenuator, at 433.175 MHz and 62.5 kHz bandwidth. The weak packets came from a third board.

| Test | No fix | `0x8B5` | `0x8A3` |
|---|---|---|---|
| Lockups after a 30 ms adjacent carrier | 67/68 | 0/68 | 0/68 |
| Weak packets received with an adjacent carrier on | 91/120 | 55/120 | 97/120 |
| Weak packets received under random adjacent LoRa traffic | 70/126 | 53/126 | 74/126 |

- On a quiet channel we found no difference between the two registers.
- Applies to SX1262 boards only. SX1268, LLCC68 and STM32WL boards have no fix, as upstream.
- The bench had no board with an external LNA.

## AGC reset

Code: `src/helpers/radiolib/SX126xReset.h` and `startReceive()` in the `Custom*.h` radio classes. `agc.reset.interval` and [temperature recalibration](#temperature-recalibration) use this reset. lusofw fixes two faults in it.

The reset puts the radio to sleep and wakes it. A wake-up sent too soon after the sleep command is lost, and every command after that waits 1 s for the radio. RadioLib waits `delay(1)`, which can return almost at once on nRF52. lusofw waits a fixed 1 ms, checks that the radio woke up and tries up to three times. The code comes from [meshcore-dev/MeshCore#4068](https://github.com/meshcore-dev/MeshCore/pull/4068).

| Reset code | Stalls with the shortest delay forced (ProMicro and T114) | Stall length |
|---|---|---|
| Before | 6/6 | 9 s |
| After | 0/300 | none |

The reset must not run during a reception, but `isReceiving()` kept state from the previous packet and could miss a new one. `startReceive()` now clears that state. At 62.5 kHz and SF7, with a reset every 0.4 s, a repeater lost 49/750 packets without this change and 6/2500 with it. With no resets it lost 8/1750, so the rest is normal bench loss. The shortest interval a user can set is 4 s, so the loss in normal use was smaller.

With `agc.reset.interval` on, the periodic reset is skipped when the node decoded a valid packet within the last interval, because the receiver is working. The check is `isAGCResetDue()` in `src/Dispatcher.h`, adapted from [meshcore-dev/MeshCore#3752](https://github.com/meshcore-dev/MeshCore/pull/3752). This is a 4 s interval on a ProMicro and a T114, both boards added together:

| | Without the skip | With the skip |
|---|---|---|
| Resets in 2 x 62 s of continuous traffic | 12 | 2 |
| Resets in 2 x 37 s with a packet every 6 s | 19 | 6 |
| Noise floor readings more than 3 dB off, continuous traffic | 20/280 | 0/280 |
| Packets lost | 1/500 | 0/500 |

The loss difference is one packet, so the gain is in the noise floor. With gaps between packets longer than the interval, the resets still run.

A receiver stuck at low gain can still hear a strong neighbour, so one reset runs every hour even with constant traffic (`AGC_FORCED_RESET_MILLIS`). Upstream's PR waits 24 hours. It also skips the reset when a packet is queued to send. lusofw doesn't, because a stuck AGC can make the channel look busy and that reset is the cure.

- Keep `agc.reset.interval` at `0` on SX1262 boards. The [AGC lockup fix](#agc-lockup-fix) already prevents the lockup, and each reset clears the noise floor history. With an interval of 4 s, a steady carrier raised the floor from -118 to -94 dBm, which weakens `int.thresh`.
- The wake-up fix applies to SX126x, LLCC68 and STM32WL radios. The state fix also applies to LR11x0. We tested only SX1262 boards on the bench.

## Loop detection

Upstream ships `loop.detect` at `minimal`. lusofw sets it to `moderate` on every version change. Moderate stops forwarding a flood packet whose path already contains the repeater's own hash twice (1-byte hashes) or once (2- and 3-byte hashes).

## Path hashes

Upstream repeaters use 1-byte path hashes (`path.hash.mode 0`). lusofw sets repeaters to 3 bytes (`path.hash.mode 2`) on every version change, which cuts false matches between repeaters whose keys start with the same bytes. A 64-byte path then holds at most 21 hops. Companions use 2 bytes (`path.hash.mode 1`). The [2026.11.1-rc5 migration](#defaults-migration) sets this once and replaces any saved value. The app can change it after that.

## Per-type forwarding filter

Build flag: `LUSOFW_PACKET_FILTER`, the same flag as the receive-side checks under [Core packet handling](#core-packet-handling). Code: `src/lusofw/PacketFilter.h`. The `LilyGo_T3_STM32_repeater_ina219` build has neither, because they do not fit in its flash.

Upstream's only per-type control is `flood.max.advert`. On repeaters, lusofw adds a rule per packet type: `deny` (all, `flood` or `direct`) and, for floods, a hop limit (`hops`) and a rate limit that allows bursts (`rate`). Direct private messages and their ACKs are always relayed. `flood.max.hash1`, `hash2` and `hash3` limit the hops of floods by path hash size, on repeaters and room servers.

`filter.unknown` limits or blocks floods whose last hop is not in the repeater's neighbour list. Upstream relays them all. This filter is a preview and unstable.

The filter starts off with no rules, and firmware upgrades do not change its settings. See [Packet filter](packet_filter.md) for the commands, the logic, examples, statistics and telemetry channels.

## Core packet handling

These apply to every firmware type, since they live in `src/`.

- Outbound packets that wait in the TX queue longer than 60 s are dropped and removed from the dedup table, so a later copy can still be relayed. Override with `MAX_PACKET_QUEUE_AGE_MS`.
- After a busy channel the retry delay is a random value from 120 to 360 ms. Upstream picks 120, 240 or 360 ms, which can keep nearby nodes in lock-step.
- Packets that arrive over a bridge (RS232, ESP-NOW or nRF52) have an SNR of 0, because no LoRa reception was measured. Upstream leaves the SNR of an unrelated earlier packet in place, and it ends up in neighbour lists, traces and discovery replies.
- Upstream MeshCore 1.19.0 drops any frame whose LoRa header says it has no CRC, since MeshCore always sends one. The LoRa header has only a 5-bit checksum, so a damaged header can clear its CRC flag; SX126x, LR11x0 and LR2021 radios then skip the payload CRC and RadioLib returns the damaged payload as valid. This check is always on. With `LUSOFW_PACKET_FILTER` (on by default), received packets get one more check. Code: `src/lusofw/PacketFilter.cpp`. The node drops encrypted packets whose ciphertext isn't a multiple of 16 bytes, because AES always pads to a full block. That check runs before the direct-forward step, so a repeater doesn't relay a transit packet it would never decrypt itself, and only applies to payload version 1. It catches packets damaged before they reached this node. It can't catch a flipped bit that keeps the length intact.

The packet pool also ignores null packets and logs a possible double free.

## Duty-cycle window

Build flag: `LUSOFW_DUTY_WINDOW`. Code: `src/lusofw/DutyCycleWindow.h`. Applies to every firmware type.

Upstream limits airtime with a token bucket that starts full and refills at the duty rate. Any hour can then carry the full bucket plus an hour of refill, about twice the limit. On a T114 with `set dutycycle 10` and traffic above the limit, an SDR measured 721 s of airtime in one hour (20%).

lusofw records measured airtime in 61 one-minute slots. The dispatcher sends a packet only if a full-MTU packet still fits in the allowance for the last hour (`3600 s / (1 + af)`). In the same test the highest hour was 358 s (10%).

A node can still spend the whole hour's allowance in one burst. It then stays silent until the oldest slots expire, up to 60 minutes, and the dispatcher drops queued packets older than 60 s. In the test the node transmitted for 7.7 minutes and was then silent for 53. `af 0` (100%) disables the check.

Relayed floods can use only 90% of the allowance. The last 10% stays free for the node's own packets, such as ACKs, replies and adverts, and for direct packets. Once a relayed flood would cut into it, the dispatcher drops that flood. `set dutycycle.reserve <0-50>` changes the share, in percent of the allowance.

| Simulated load, `dutycycle 10` | Admin commands ACKed within 30 s, no reserve | With the 10% reserve |
|---|---|---|
| 12% | 66% | 100% |
| 20% | 44% | 100% |
| 40% | 25% | 99% |

The simulation used SF8, a 32-packet pool and one admin command a minute. Relaying still stops for 27 to 50 minutes at a time when the load stays above the limit. Heavy direct traffic can use up the reserve too, and a node whose own and direct packets already fill the allowance relays no floods.

An SDR run of 75 minutes on a T114 measured 359 s in the highest hour. Relaying stopped at 322 s, and the node's own adverts kept going out. The simulation and this run used the MeshCore version of the same code ([MeshCore #4268](https://github.com/meshcore-dev/MeshCore/pull/4268)).

`set dutycycle` accepts 10-100%. The firmware clamps `af` to 0-9 on load, so lower values reverted to 10% on reboot.

## CLI numbers

Build flag: none. Code: `StrHelper::parseUInt` in `src/helpers/TxtDataHelpers.h`.

Upstream reads most numeric arguments with `atoi()`, which turns `abc` into 0 and `12x` into 12. `set flood.max 256` also wraps to 0. The CLI replies `OK` and the repeater stops relaying floods.

lusofw accepts only a whole decimal number (`bridge.txpower` also takes a minus sign) inside the command's range. For anything else it returns an error and keeps the old value. This covers `flood.max`, `flood.max.unscoped`, `flood.max.advert`, `flood.advert.interval`, `advert.interval`, `bridge.delay`, `bridge.baud`, `bridge.channel`, `bridge.txpower`, `extra.sf`, `tempradio` (SF, CR and minutes) and `setperm`. `setperm <pubkey>` followed by a space and no number still removes the entry.

`set bridge.source` accepts `rx`, `tx`, `logRx` or `logTx` and returns an error for anything else. Upstream replies `OK` to `logRx` but selects `logTx`.

## nRF52 wireless bridge

The `*_repeater_bridge_nrf52` builds link nearby repeaters through the nRF52's own 2.4 GHz radio. The repeaters can use different LoRa settings. The code is a port of [meshcore-dev/MeshCore#3514](https://github.com/meshcore-dev/MeshCore/pull/3514). It cannot talk to ESP-NOW bridges, because the nRF52 radio cannot send or receive Wi-Fi frames.

The bridge is on by default. Both ends need the same `bridge.channel` and `bridge.secret`. Every lusofw build has the same default secret, so set your own to keep other bridges in range out of your link. `bridge.txpower` sets the 2.4 GHz power. See [CLI commands](cli_commands.md) for the ranges. The bridge does not acknowledge or resend frames, so a collision or a single wrong bit loses the packet.

Unplugging USB stops the crystal clock the radio needs. The bridge checks the clock and restarts itself when that happens.

The port follows the PR up to commit `1b396058`, which changed the on-air format. Boards built from an older version of the PR cannot talk to this one, so flash both ends.

lusofw also fixes a [timer bug in the PR](https://github.com/meshcore-dev/MeshCore/pull/3514#issuecomment-8138821481) that could stop the bridge transmitting for about 23.7 days, starting 24.9 days after boot or after the last busy-channel backoff.

Builds exist for RAK4631, RAK3401, Heltec T114, Heltec T096, Xiao nRF52, SenseCAP Solar, ProMicro and Wio Tracker L1. Releases do not include the Wio Tracker L1 bridge build, so compile that one yourself.

## Neighbours

Each repeater neighbour expires 48 hours after it was last heard, through a direct advert, a discovery reply or a flood it relayed. Every new one restarts the 48 hours for that neighbour only.

A relayed flood identifies the neighbour by the last hash in its path. It counts only when that hash has 2 or 3 bytes and matches a single neighbour. It never adds a neighbour to the list. Upstream refreshes a neighbour only from adverts and discovery replies.

The SNR in the neighbour list is a moving average for each repeater. Each new reception has a weight of 1/8. Upstream shows the last value.

The average and the refresh from relayed floods need the `LUSOFW_PACKET_FILTER` build flag, which is on by default. Without it, both work as upstream.

`set discover.neighbors.interval <hours>` repeats `discover.neighbors` every 6 to 168 hours. It is off by default (`0`). In upstream the operator sends each request by hand.

When the [unknown neighbour filter](packet_filter.md#unknown-neighbours) is active, the repeater also sends one request 30 to 60 s after boot, because the list is empty then.

## Location in adverts

With the `share` policy, adverts carry the GPS position. If there is no GPS fix yet, or the build has no GPS, they carry the latitude and longitude set with `set lat` / `set lon` instead of 0,0. Upstream sends 0,0. A build without GPS can still have `share` saved from an earlier GPS firmware and has no `gps advert` command to change it. The `none` and `prefs` policies behave as upstream in every build. Proposed upstream in [meshcore-dev/MeshCore#3391](https://github.com/meshcore-dev/MeshCore/pull/3391).

## Build changes

- Default node name is `lusofw-<version>` for repeater, room server and sensor, instead of `repeater`, `Test BBS` and `sensor`. Per-variant names are removed with `build_unflags`.
- `ENABLE_ADVERT_ON_BOOT` is off: repeaters, room servers and sensors do not advertise on boot.
- GPS is removed from most variants. ThinkNode M4 builds keep it, as do the Heltec T114, SenseCAP MeshTracker X1, SenseCAP Solar P1, Seeed T1000-E, Wio Tracker L1, ThinkNode M8 and Muzi Base superIO companion builds.
- Sensor drivers are cut to AHTx0, BME280, BMP280 and INA3221. SHTC3 is added on RAK4631 and RAK3112 (RAK1901). Upstream also builds SHT4x, LPS22HB, INA219, INA226, INA260, MLX90614, VL53L0X, BME680 and BMP085.
- Extra build targets: Heltec V4 RS232 bridge, Heltec V4 R8 ESP-NOW bridge, SenseCap Solar RS232 bridge. The bridges themselves are upstream code. The [nRF52 wireless bridge](#nrf52-wireless-bridge) has its own targets.
- `MESH_DEBUG` and `LUSOFW_RADIO_DEBUG` are on in `platformio.ini`. Release builds strip them with `DISABLE_DEBUG=1`. The LilyGo T3 STM32 repeater always builds without them, because they do not fit in its flash.
- `LUSOFW_STEALTH_MODE` (off by default) makes a repeater ignore node discovery requests.
- Each supported nRF52 board has a flash-erase UF2, built by the `<Board>_flash_erase` envs in `variants/flash_erase/platformio.ini`. The boards are Heltec T114, ProMicro, RAK3401, RAK4631, SenseCAP Solar and Xiao nRF52. Copy the file to the UF2 drive and it erases internal flash from `0xD4000` up to the bootloader at `0xF4000`, which holds both file systems. On boards with QSPI flash it also erases the whole external chip. It then reboots into the UF2 drive, ready for a clean firmware install. Every release ships these files. Add a board to the env file when lusofw starts building firmware for it.

## Board fixes

- nRF52: clears the GPREGRET register at boot and before power-off, so a stale DFU value cannot drop the device into the bootloader.
- nRF52: `start ota` always reboots into the bootloader, which runs the update. Upstream starts a BLE DFU service in the firmware first. GDFU opens radio DFU, and Adafruit and OTAFIX open BLE DFU. The reply is `OK: 0x<target_id>`, the low 32 bits of the BLE address, which is the ID GDFU beacons. The mesh is down while the bootloader waits. With no update, GDFU returns to the firmware after 10 minutes and the current Adafruit bootloader after 6. OTAFIX 2.3 has no idle timer and waits until an update or a reset. We recommend the GDFU bootloader on the boards it supports. The [FAQ](faq.md#73-q-is-there-a-way-to-lower-the-chance-of-a-failed-ota-device-firmware-update-dfu) lists them with the install steps.
- Heltec T114: True-colour Portuguese boot logo and DejaVu Sans font.
- LilyGo T-LoRa V2.1-1.6: user button removed. GPIO0 floats on this board and could be read as a long press that powers the repeater off.
- LilyGo T-Echo Lite: uses the SX126x LDO regulator.

## Display

- `LUSOFW_BOOT_LOGO_PT`: Portuguese boot logo instead of the MeshCore wordmark.
- `LUSOFW_LIPO_CURVE`: battery percentage follows a LiPo discharge curve instead of a linear voltage map. The repeater home screen shows it.
