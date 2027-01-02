# Changelog

This is the English translation of [CHANGELOG.md](CHANGELOG.md). If the two differ, `CHANGELOG.md` is correct.

## [Unreleased]

Based on MeshCore v1.19.0
main@a2921870ce519bc05db29e1a8aa6d717ba19624c

### Features

- UPSTREAM: Synced with MeshCore v1.19.0 (companion/repeater/room-server). Upstream now always drops packets whose LoRa header says they have no CRC. lusofw's own check (`lastRxHasCRC`, rejecting on a driver error) was removed, and the `LUSOFW_PACKET_FILTER` flag now covers only ciphertext alignment.
- UPSTREAM: Synced with MeshCore v1.18.0 (companion/repeater/room-server). `CommonRadioPrefs` now handles the radio commands (`set/get af`, `dutycycle`, `tx`, `int.thresh`, `cad`, `rxdelay`, `txdelay`, `direct.txdelay`, `agc.reset.interval`, `multi.acks`, `radio.rxgain`, `path.hash.mode`). `set tx`, `set af` and `set dutycycle` still lock out AutoRegions (`radio_manual`).

- NRF52: `start ota` always reboots into the bootloader, which runs the update. The BLE DFU service in the firmware is gone, which frees about 34 KB of flash on repeaters. GDFU opens radio DFU, and Adafruit and OTAFIX open BLE DFU. The reply is `OK: 0x<target_id>`, the low 32 bits of the BLE address. **Warning:** the node leaves the mesh while the bootloader waits. OTAFIX 2.3 has no timeout and returns to the firmware only after an update or a reset, so do not send `start ota` to a remote node that runs OTAFIX.
- DOCS: The FAQ now recommends the GDFU bootloader instead of OTAFIX on the boards that GDFU supports. The T1000-E is supported only with the Companion Bootloader, as a proxy that updates other boards. OTAFIX is still the option to update the T1000-E itself over Bluetooth, and for boards that GDFU does not support.

- REPEATER: Added a 2.4 GHz wireless bridge for nRF52 boards (build flag `WITH_NRF52_WIRELESS_BRIDGE`), ported from PR [meshcore-dev/MeshCore#3514](https://github.com/meshcore-dev/MeshCore/pull/3514). Two nearby repeaters exchange packets over the nRF52's internal radio and can use different LoRa settings. In these builds, the bridge is on by default. `set bridge.channel` accepts 1-3 (2482, 2450 and 2424 MHz) and the new `set bridge.txpower` accepts -20 to 8 dBm (default 4). The bridge does not talk to ESP-NOW bridges. It restarts when the high-frequency crystal (HFXO) stops, which happens when the USB cable is unplugged. The port includes commit `1b396058` of the PR, which removes the address from the hardware CRC (nRF52840 anomaly 245) and changes the on-air format: boards with an earlier version of the bridge must be updated.

- ADVERTS: With the `LUSOFW_ADVERT_VERSION` build flag (on by default), adverts now include the lusofw version in 2 bytes, in the `feature 2` field. One bit tells official builds apart from all others. The node name is never shortened. On repeaters whose name leaves no room, one in every seven scheduled flood adverts carries the version and location instead of the name. Companions ignore that advert and keep the contact's name. Tools using `meshcore.js` 1.11.0 or earlier must be updated, because they show these bytes at the start of the name.

- CLIENT: The SenseCAP MeshTracker X1, SenseCAP Solar P1, Seeed T1000-E and Wio Tracker L1 companions now include GPS. The Heltec T1 companion no longer does.

- REPEATER: With the `LUSOFW_PACKET_FILTER` build flag (on by default), added a forwarding filter by packet type (`set filter <type> ...`). For each payload type (`req`, `resp`, `txt`, `ack`, `advert`, `grp_txt`, `grp_data`, `anon_req`, `path`, `trace`, `multipart`, `control`, `raw`) you can block forwarding (`deny` for everything, `deny flood` or `deny direct` for one route type) and, for floods only, cap the number of hops (`hops <n>`) or apply a per-period quota that allows bursts (`rate <soft> <hard>`): the first `soft` packets go out immediately, between `soft` and `hard` one packet goes out every `period / (hard - soft)`, and once `hard` is reached the type is no longer forwarded until the oldest packets leave the window. The period (`set filter.period`, 10-3600 s, default 60 s) is a sliding window, so no more than `hard` packets are ever forwarded in any period. Rules apply only with `set packet.filter on` (default `off`; when `off`, nothing is checked or counted and the rules are kept). The rule is evaluated after `flood.max.*`, regions and loop detection; a copy that was already forwarded does not use quota. Direct `txt`, `ack` and `multipart` packets are always forwarded, so that private messages and their acknowledgements are not blocked. Packets addressed to the repeater itself are always processed. All types start `off`. `get filter` lists the active rules. Full documentation, with examples, is in `docs/packet_filter.md`.

- REPEATER: `get filter.stats` shows what each half of the packet filter dropped and why: frames received without a header CRC or with misaligned ciphertext, packets the per-type filter let through, drops per rule (`deny`, `hops`, `pace`, `hard`), drops by `flood.max.hash1/2/3` and the most recent drop (type, reason, hops and how long ago). `get filter <type>` now shows `passed` and `dropped` for that type. The counters live in RAM; `clear stats` resets them to zero. The repeater also sends a summary, to administrators only, on channels 64 to 71 of the app's Telemetry tab (filter drops and passes by type, drop percentage, receive-side drops, drops per rule and by the hash-size limits).

- REPEATER: With the same flag, added `set flood.max.hash1|hash2|hash3 <n>`, which limits the hops of flood packets by the hash size of their path (1, 2 or 3 bytes), regardless of type. The defaults are the maximum number of hops a 64-byte path can hold (`64`, `32`, `21`), which means no extra limit.
- REPEATER: The new `filter.defaults` command deletes all per-type rules, turns the filter off (`packet.filter off`) and restores the period (60 s) and the hash-size limits (`64/32/21`), without a reboot.
- REPEATER (preview, unstable): With the same flag, added `set filter.unknown off|deny|rate <soft> <hard>`, which blocks or limits floods whose last hop is not in the neighbour list. All unknown neighbours share one quota, which uses the `filter.period` period. Floods heard straight from their sender and direct packets always pass, because they do not say who transmitted them. If the first copy of a packet comes from an unknown neighbour and is dropped, a later copy from a known neighbour is still relayed. With an empty neighbour list, for example after a reboot, everything is relayed; `set filter.unknown.strict on` applies the rule in that case too. Both start `off`, need `set packet.filter on` and are reset by `filter.defaults`. `get filter.unknown` shows the rule, the number of neighbours and the counters.
- REPEATER: Added `set discover.neighbors.interval <hours>` (6-168, default `0`, meaning off), which repeats the `discover.neighbors` request automatically. With the unknown neighbour filter active, the repeater also sends one request 30 to 60 s after boot, because the neighbour list is empty then.
- REPEATER: With the `LUSOFW_PACKET_FILTER` build flag (on by default), the SNR of each neighbour is now a moving average, in which each new reception has a weight of 1/8. Before, the list showed the last value. Floods relayed by a neighbour now also update its SNR and last-heard time, which restarts the 48 h. Only 2-byte or 3-byte hashes that match a single neighbour count. A flood never adds a neighbour to the list. That takes a direct advert or a discovery reply.

- RADIO: With the `LUSOFW_TEMP_RECAL` build flag (on by default), the radio is recalibrated when the board temperature changes by 5 °C. The temperature is read every hour and the change is confirmed 15 s later. Recalibration never interrupts a transmission or a reception, and the noise floor settles again in about 60 s. It applies to nRF52 and ESP32 boards with SX126x, LLCC68 or LR11x0 radios. The `set temp.recal on|off` command (default `on`) turns recalibration on or off.

- REPEATER: Each upgrade now sets `path.hash.mode` to `2` (3-byte path hashes, previously 2), `flood.max` to `32` (previously 64) and `flood.max.advert` to `6` (previously 8). A value set by hand stays until the next upgrade.
- REPEATER: The upgrade turns `cad` off once. If you turn it on after the upgrade, it stays on.
- REPEATER: The upgrade sets `int.thresh` to `auto` once and replaces any saved value, `0` included. A value set after the upgrade stays.
- CLIENT: The upgrade applies the same radio defaults as the repeater, once. It turns `cad` off, sets `int.thresh` to `auto` and, on SX1262 boards, sets `agc.reset.interval` back to `0`. It replaces any saved value, including an `int.thresh` of `0`. A value set after the upgrade stays.

### Fixes
- RADIO: An AGC reset can no longer stall the node for about 9 s. The firmware could wake the radio too soon after sleep, and every command after that waited 1 s. After such a stall, the SX1262 AGC lockup fix was also lost until the next reset. The problem affected SX126x, LLCC68 and STM32WL radios with `agc.reset.interval` or with `temp.recal`, which is on by default. With the worst-case delay forced on a ProMicro and a T114, the node stalled in 6/6 resets before the fix and in 0/300 after it. Ported from PR [meshcore-dev/MeshCore#4068](https://github.com/meshcore-dev/MeshCore/pull/4068).
- RADIO: An AGC reset no longer cuts packets off during reception. The firmware kept state from the previous packet and could conclude that the channel was free. On a bench at SF7, with a reset every 0.4 s instead of the 4 s minimum, the repeater lost 49/750 packets before the fix and 6/2500 after it. With no resets it lost 8/1750. Applies to SX126x, LLCC68, STM32WL and LR11x0 radios.
- DOCS: The FAQ no longer recommends `set agc.reset.interval 4` on SX1262 boards. lusofw already includes the AGC lockup fix, and each reset clears the noise floor history.
- REPEATER: On SX1262 boards, the upgrade sets `agc.reset.interval` back to `0` once, to remove the `4` that the FAQ recommended. A value set after the upgrade stays. Boards with other radios keep their saved value.
- RADIO: With `agc.reset.interval` on, the node skips the AGC reset if it received a valid packet within the last interval. Each reset clears the noise floor history. On a bench with a ProMicro and a T114, with continuous traffic and a 4 s interval, there were 2 resets instead of 12 in about 2 minutes. Noise floor readings more than 3 dB off went from 20/280 to 0/280. Packet loss did not change. The node still resets at least once an hour, because a receiver stuck at low gain can still hear a strong neighbour. Nothing changes with the default value, `0`. Adapted from PR [meshcore-dev/MeshCore#3752](https://github.com/meshcore-dev/MeshCore/pull/3752).
- RADIO: A strong off-channel signal no longer locks the SX1262 receiver at minimum gain. The node went deaf until reception restarted. The fix now applies to every SX1262 board (before, only six variants) and uses register `0x8A3`, like ST's driver for the STM32WL. Upstream uses `0x8B5` by default. On a bench with a T114 and a ProMicro, the lockup happened in 67/68 trials without a fix and in 0/68 with either register. With an adjacent carrier on, the node received 97/120 weak packets with `0x8A3` and 55/120 with `0x8B5`. The `SX126X_REGISTER_PATCH` build flag selects the register (`2` = `0x8A3`, `1` = `0x8B5`, `0` = none). Ported from PRs [meshcore-dev/MeshCore#3824](https://github.com/meshcore-dev/MeshCore/pull/3824) and [#4187](https://github.com/meshcore-dev/MeshCore/pull/4187).
- REPEATER: Each neighbour expires 48 h after it was last heard (direct advert or discovery reply). That time is now measured with uptime instead of the clock. Before, a clock correction after boot could remove neighbours heard minutes earlier from the list.
- RADIO: The noise floor no longer uses the history of the previous frequency when the radio parameters change, `tempradio` included. Before, with `int.thresh` on, a free channel could read as busy for about 30 s, or indefinitely if the noise rose by more than 14 dB. Readings of `-125` and `-126` dBm count again; without them, the floor stayed at `0` on a very quiet channel and the channel check detected no signal at all. Right after boot, a single noisy window no longer raises the floor.
- RADIO: The `ERR_EVENT_PKT_EXPIRED` error flag (packet expired in the transmit queue) moves from bit 3 to bit 4 of `err_events`. Upstream MeshCore reserved bit 3 for `ERR_EVENT_WATCHDOG_RESET`, so a client that decoded the stats with the upstream map showed an expiry as a watchdog reset.
- RADIO: The busy-channel timeout no longer forces a transmission after 4 s. The packet stays in the queue and the node checks the channel again after the usual delay. The timeout flag is kept; queue expiry still limits the wait. On a bench with two WSL3 boards at 433.175 MHz, an SF9 companion started transmitting inside a generator's SF10 packet in 9/10 trials with RSSI and 9/10 with RSSI+CAD before the change, and in 0/10 with both after it; transmission times were measured with an RTL-SDR.
- RADIO: With the `LUSOFW_PACKET_FILTER` build flag (on by default), the node drops corrupted received packets. The LoRa header has only a 5-bit checksum. When an on-air error clears the "CRC present" bit, SX126x, LR11x0 and LR2021 radios do not check the payload CRC and RadioLib delivers the packet as valid. The repeater forwarded it with a new CRC and the next nodes accepted it. Since the v1.19.0 sync, upstream does that check. The flag drops encrypted packets whose ciphertext is not a multiple of 16 bytes, which catches packets that were already corrupted before they reached the node. This check runs before direct routing, so that a repeater does not retransmit a packet in transit that it would never decrypt, and applies only to V1 payloads. In a field log, about 6% of received packets had flipped bits or invalid lengths.
- DUTY CYCLE: With the `LUSOFW_DUTY_WINDOW` build flag (on by default), the duty-cycle limit now uses a 1 h sliding window with 1 min slots instead of the token bucket. The token bucket allowed up to about 2× the limit in any hour and each transmission could exceed the budget. On a T114 with `set dutycycle 10`, the SDR measured 721 s of transmission in one hour (20%) with the token bucket and 358 s (10%) with the window. After using up the hour's limit, the node stays silent until the oldest slots expire (up to 60 min).
- DUTY CYCLE: Relayed floods can use only 90% of the duty-cycle limit. The other 10% is reserved for the node's own packets (ACKs, replies and adverts) and for direct packets. Before, an overloaded repeater stopped answering admin commands until the oldest slots expired: in a simulation with 20% load and `set dutycycle 10`, the share of commands acknowledged within 30 s went from 44% to 100%. The new `set dutycycle.reserve <0-50>` command changes the reserve.
- CLI: The `set flood.max`, `flood.max.unscoped`, `flood.max.advert`, `flood.advert.interval`, `advert.interval`, `bridge.delay`, `bridge.baud`, `bridge.channel`, `extra.sf`, `tempradio` and `setperm` commands reject values that are not a valid integer. Before, `set flood.max abc` or `set flood.max 256` saved `0`, replied `OK` and the repeater stopped forwarding floods.
- CLI: `set bridge.source` accepts `rx`, `tx`, `logRx` and `logTx` and rejects any other value. Before, `set bridge.source logRx` replied `OK` but selected `logTx`.
- REPEATER: Packets received over the bridge (RS232, ESP-NOW or nRF52) now have an SNR of 0. Before, they kept the SNR of an unrelated earlier packet, which showed up in the neighbour list, traces and discovery replies.
- REPEATER: The nRF52 wireless bridge can no longer stop transmitting for about 23.7 days. This happened from 24.9 days after boot, or after the last busy-channel backoff, while reception kept working. Restarting the bridge did not help and, past that point, could trigger it. [Reported on the upstream PR](https://github.com/meshcore-dev/MeshCore/pull/3514#issuecomment-8138821481).
- CLI: `set dutycycle` accepts only 10-100%. On reboot, the firmware silently raised values below 10% to 10% (`af` 9). At 1%, packets expired in the queue (60 s) before they could be sent.
- REPEATER: The 2026.9.1 migration now also turns on RX boosted gain on the SX1262 and SX1268 boards where it was skipped: Xiao S3, Tenstar C3, Nibble Zero Connect, R1 Neo, Heltec MeshPocket V2, GAT562, LilyGo T-Beam 1W, Generic E22 and Meshadventurer. Nodes already running 2026.9.1 or later keep their saved value.
- REPEATER: On a fresh install, tier 3 is applied after the defaults migration. Before, the 2026.7.1 migration restored the upstream delays and `get tier` reported `3` with the wrong values. Nodes already affected are corrected automatically at boot, according to the stored tier.
- CLIENT: Restored 2-byte path hashes (`path_hash_mode=1`) as the default on fresh installs, as announced in 2026.7.1. The default was lost when the companion prefs were rewritten. On companions with saved prefs, the upgrade sets this value once and replaces the old one. A value set after the upgrade stays.
- LILYGO T-LORA V2.1-1.6: Removed the user button (`PIN_USER_BTN`, GPIO0), which this board does not have. A floating GPIO0 could be read as a long press and power off the repeater (`Powering Off`) right after boot.

#### Build and configuration

- BUILD: Removed the per-variant advert names. Repeaters, room servers and sensors use `lusofw-<FIRMWARE_VERSION>` as the initial name.
- BUILD: Every release includes a flash-erase UF2 for the supported nRF52 boards: Heltec T114, ProMicro, RAK3401, RAK4631, SenseCAP Solar and Xiao nRF52. Copied to the UF2 drive, it erases internal flash from `0xD4000` up to the bootloader at `0xF4000`, where both file systems are. On boards with QSPI flash, it also erases the whole external chip. It then reboots into the UF2 drive, ready for a clean install.
- BUILD: Added the `*_repeater_bridge_nrf52` environments for RAK4631, RAK3401, Heltec T114 (with and without screen), Heltec T096, Xiao nRF52, SenseCAP Solar, ProMicro and Wio Tracker L1.
- CI: Added the `*_repeater_bridge_nrf52` variants of the nRF52 boards that also have an RS232 bridge (RAK4631, Heltec T114 with and without screen, Heltec T096, Xiao nRF52, SenseCAP Solar and ProMicro), and also of the RAK3401, to the pre-release and release workflows.
- BUILD: Added the `heltec_v4_r8_repeater_bridge_espnow` environment for the Heltec V4 R8 repeater with an ESP-NOW bridge.
- BUILD: The `Heltec_v3_repeater_bridge_espnow` environment compiles again. It was missing the `-I src/helpers/ui/server` flag, needed since the MeshCore v1.19.0 sync, and the build failed with `UITask.h: No such file or directory`.
- BUILD: The `WioTrackerL1_repeater`, `WioTrackerL1_room_server` and `WioTrackerL1_kiss_modem` environments compile again. They were missing the `stevemarple/MicroNMEA` library, and the build failed with `MicroNMEA.h: No such file or directory`. The library moves to the `[WioTrackerL1]` base section.
- BUILD: The STM32WL repeaters (Wio-E5, Wio-E5 mini, Tiny Relay, Nucleo WL55JC, LilyGo T3 STM32 and RAK3x72) compile again. The firmware exceeded the 224 KB of available flash, so these boards no longer include automatic regions (`LUSOFW_AUTO_REGIONS`). Regions, TX power and duty cycle must be set by hand. The LilyGo T3 STM32 repeater also builds without debug logs, and its INA219 variant does not include the packet filter (`LUSOFW_PACKET_FILTER`). The RAK3x72 had no `LORA_TX_POWER`, which is now 22.
- TESTS: The `test_companion_node_prefs` test compiles and runs again in the `native` environment.
- DEVCONTAINER: Added GitHub CLI and the C/C++ extension; updated the Claude Code configuration and extensions.

## [v2026.9.2] - 26/09/2026

Based on MeshCore v1.17.1
main@d92964352441e53b93e8667b802e04f6e072b39e

#### Build and configuration

- BUILD: Turned off stealth mode (`LUSOFW_STEALTH_MODE`), which had been left on by mistake in the previous version.
- CI: Added the `heltec_v4_repeater_bridge_rs232` variant to the pre-release and release workflows.

## [v2026.9.1] - 23/09/2026

Based on MeshCore v1.17.1
main@d92964352441e53b93e8667b802e04f6e072b39e

### Features

- REPEATER: Automatic assignment of geographical regions from the coordinates saved in the node preferences.
- REPEATER: The Heltec T114 boot and shutdown screen now shows the Portugal RGB565 colour logo, matching the companion radio.
- RADIO: New automatic mode for the interference threshold (`set int.thresh 255`, `get int.thresh` replies `auto`), guarded by the `LUSOFW_RADIO_AUTO_THRESH` build flag.
- CLIENT: The RSSI interference threshold (listen-before-talk) is now applied on the companion radio; until now it was fixed at 0 (off). The `int_thr` preference is now persisted in the prefs and, with the `LUSOFW_RADIO_AUTO_THRESH` flag, fresh installs and upgrades without a saved value use automatic mode (`255`, threshold derived from the current SF); an explicitly saved `0` keeps the feature off.
- REPEATER: Added advert protection (`LUSOFW_ADVERT_PROTECT`): each remote repeater's advert is repeated at most once every 12 hours (per public key); duplicate adverts are still processed locally but no longer retransmitted. The reason is very old firmware that often enters a boot loop and causes advert storms for hours.
- REPEATER: Automatic region assignment in Portugal creates `#pt-433` for 433 MHz and `#pt-868` for 868 MHz, as children of `#pt`.
- REPEATER: Added a persistent tier profile with `set tier <0-3>` and `get tier`. Each level applies the `rxdelay`, `txdelay` and `direct.txdelay` values suited to infrastructure, regional coverage, local coverage or personal/indoor use; fresh installs and migrations use level 3. The upstream `get role` command again reports the firmware role (e.g. `repeater`).
- REPEATER: Loop detection (`loop.detect`) now defaults to moderate sensitivity (`LOOP_DETECT_MODERATE`) instead of minimal.

### Security

- REPEATER: Network time sync now accepts clock corrections in either direction (including backwards).
- REPEATER: Added a sanity limit against impossible forward jumps (buggy or compromised timekeeper).

### Fixes

- RADIO: The noise floor is now the median of the last 30 windows of 2 s. With the mean of the last window, a continuous interfering signal raised the floor and the channel check stopped seeing it after 2 s. `int.thresh auto` is now a fixed threshold of 6 dB above the floor instead of the per-SF table (8 to 16 dB); floor variation does not depend on SF. `set int.thresh auto` is accepted in the CLI. On a T114 at 433.175 MHz with a carrier at +7 dB over the floor, the previous version deferred 0 of 12 transmissions; this one deferred 5 of 6.

- RADIO: The busy-channel check (listen before talk) reads RSSI three times, 4 ms apart, and treats the channel as busy if any read exceeds the threshold. A single read could land on a dip of the interfering signal and let transmissions through on a busy channel.

- RADIO: The noise floor calculation ignores `-127` dBm RSSI samples. The SX1262 returns `-127` for a few ms after `startReceive()` or a transmission, before it has a real measurement; upstream included that value in the average and lowered the floor by up to 1 dB in the next window.

- CLIENT: The GPS home page is now hidden from the carousel when no GPS is detected on the serial port at boot, instead of always appearing when `ENV_INCLUDE_GPS` is on.
- REPEATER: Fixed flood advert sending: it now respects `default_scope` and the path hash mode (`path_hash_mode` in the preferences).
- REPEATER: Removed the probabilistic reduction of flood adverts.
- REPEATER: Fixed a buffer overflow in the serial command accumulator.
- NRF52: The GPREGRET retention register is cleared (0) at boot and before SYSTEMOFF, so that a leftover DFU magic value does not make the device boot into bootloader mode.
- RADIO: On boards with an external power amplifier (LilyGo T-Beam 1W), the EU regulatory derivation now subtracts the documented PA gain from each sub-band's conducted power limit (`LUSOFW_TX_PA_GAIN`); the power delivered at the antenna connector no longer exceeds the band limit by about 10 dB.
- REPEATER: The rate limiters (anonymous requests and neighbour discovery) re-anchor the window when the clock jumps backwards (timekeeper correction), instead of refusing replies for the whole correction delta.
- REPEATER: The `tempradio` timeout saturates at 35 791 minutes (the maximum the internal timer can represent), instead of overflowing and collapsing the window to about 2 seconds.
- REPEATER: An existing but unreadable or truncated `/regions2` file (for example, after power loss during a write) is now reported at boot, instead of silently loading a partial map; a missing file (fresh install) stays silent.
- RADIO: The `int.thresh` preference is no longer reset on every firmware version change: a threshold set by the user is kept across updates. The one-time migration before 2026.9.1, which installs automatic mode (255) when there was no saved value, stays.
- REPEATER: The transmit and receive delays (`rxdelay`, `txdelay` and `direct.txdelay`) are no longer reset on every firmware version change, which keeps the configured tier profile (`tier`) and any manual adjustments.

#### Improvements

- CLIENT: Moved the shared `BootScreen` (boot logo), `BatteryCurve` (LiPo discharge curve) and `SmartAdverts` (deterministic advert scheduling) modules to `src/lusofw/`, removing duplicated code between the UIs; no behaviour change.
- RADIO: The RSSI/CAD logs in `isChannelActive()` and the TX completion log in the `Dispatcher` are now guarded by the `LUSOFW_RADIO_DEBUG` flag.
- CLI: Added reading of the ESP32 boot reason (`get pwrmgt.bootreason`).
- CLI: Hardened safe string copying in command handling.
- RADIO: Adjusted the CAD retry delay to a range of 120 to 360 ms.

#### Observability

- DISPATCHER: Added debug logs for TX completion.
- STATS: Removed unused parameters in reply formatting.

#### Build and configuration

- BUILD: Added the `LUSOFW_LIPO_CURVE` and `LUSOFW_BOOT_LOGO_PT` flags, which let you revert the LiPo battery curve and the boot logo to upstream behaviour without editing code.
- BUILD: Turned the dead `#if 0` blocks in the UIs (ui-new/ui-orig) into named guards and removed duplicated reference code.
- BUILD: `examples/simple_room_server/MyMesh.cpp` reverted to the upstream content: new room server installs now use MeshCore's default flood advert interval (47 h); existing installs are not affected.
- BUILD: Removed cosmetic differences from upstream and normalised the CRLF line endings in the `minewsemi_me25ls01` and `wio_wm1110` variants, reducing conflicts in future syncs.
- BUILD: Added the `DISABLE_DEBUG` variable to the build process.
- BUILD: Reorganised the build flags in platformio.ini.
- BUILD: Added the build environment for the RS232 bridge (`heltec_v4_repeater_bridge_rs232`) on the Heltec v4.

### Notes

- REPEATER: On any firmware version change, the `cad`, `loop.detect`, `path.hash.mode`, `flood.advert.interval`, `advert.interval` and `advert_loc_policy` preferences are reset to the firmware defaults; values set by the user are discarded.

## [v2026.7.1] - 01/07/2026

Based on MeshCore v1.16.0
main@e8d3c53ba1ea863937081cd0caad759b832f3028

### Features

- Added SHTC3 temperature/humidity sensor support (fixed I²C address 0x70) to the environment-sensor manager.
- Added smart adverts: deterministic, collision-resistant flood-advert scheduling over a rolling 23h window, with each node's slot derived from its name and public key plus per-cycle jitter.
- Disabled the per-hop probabilistic forwarding filter (`P(h)=0.308^(hops-1)`) that randomly dropped flood adverts as they propagated.
- Implemented hardware Channel Activity Detection (CAD) listen-before-talk before each transmit, enabled by default (Cherry-picked upstream PR #1727).
- Loop detection is now enabled by default at `LOOP_DETECT_MINIMAL` sensitivity (previously off).
- Outbound packets are now expired and dropped once they exceed the maximum queue age (`MAX_PACKET_QUEUE_AGE_MS`).
- Reverted the default airtime (duty-cycle) factor to 1.0, i.e. a 50% duty cycle, rolling back the prior setting that caused internationalization-related issues.
- The repeater home screen now surfaces battery charge as an intuitive percentage, so remaining power can be read at a glance.
- The repeater path-hash mode now defaults to 2 bytes (`path_hash_mode=1`), up from 1 byte.

### Client

- Implemented hardware Channel Activity Detection (CAD) listen-before-talk before each transmit, enabled by default (Cherry-picked upstream PR #1727).
- Rendered the T114 boot logo as a true-color RGB image at its native panel resolution (192×54).
- Shrunk the T114 battery indicator icon to 16×8 logical pixels.
- Switched the T114 ST7789 font to DejaVu Sans UI.
- The client path-hash mode now defaults to 2 bytes (`path_hash_mode=1`), up from 1 byte.

### Security

- Fixed network time replay vulnerability; reject time-source timestamps not newer than the last accepted one.
- Enforce initial sync (forward-only) vs maintenance sync (±60s), replacing the symmetric ±30s logic that allowed backward clock moves.

### Improvements

- Updated MeshCore website links and logo placement across the UI and splash screens.

### KTLO

- Added `--upload ` argument to `build.sh` to compile and upload firmware in a single command.
- Increased the GitHub Actions parallel job limit and updated the PlatformIO dependencies.
- Removed the `ENABLE_CONSENSUS_TIME_SYNC` feature from the codebase.

## [v2026.5.2] - 25/05/2026

Based on MeshCore v1.15.0
main@ecd0cfc1c133aad93e65257f002151591f6bcfd9

### Features

- Add support for the Seeed P1 Pro bridge type
- Restrict the “01” advert reduction to repeaters only

## [v2026.5.1] - 22/05/2026

Based on MeshCore v1.15.0
main@ecd0cfc1c133aad93e65257f002151591f6bcfd9

### Features

- Update versioning scheme to year.month.release format (e.g. 2026.5.1)
- Include Lora longer preamble #1954 to improve 868MHz performance in Portugal
- Reduce advert rate from 3 to 1 within the permitted broadcast window
- Prevent advert from mobile repeaters identified with (01)

## [v0.0.7] - 01/04/2026

Based on MeshCore v1.14.1
main@467959cc3bfc884e5f3425caac89453a450151b6

### Features

- Increase default airtime factor to 9.0 (targets ~10% duty cycle)
- Set default `flood_advert_interval` to 24 hours (instead of disabled)
- Only schedule flood advert timers when `flood_advert_interval` is greater than 0
- Add version-aware defaults migration with persisted firmware version tracking
- Apply only defaults newer than the stored version during migration
- `radio.lna` renamed to `radio.rxgain`, use with `get` and `set`
- Add rs232 support for Xiao NRF52 (serial1, rx(7), tx(6))

## [v0.0.6] - 06/03/2026

Based on MeshCore v1.14.0
dev@3fe2dd7f48733fe77da7549cd24ef28bf07e1e5a

### Features

- Disable advert interval by default (was 2 minutes)
- Disable flood advert interval by default (was 12 hours)
- Enable listen before talk with interference threshold of 14
- Refactor buildAdvertData to use prefs when no GPS support is enabled
- Set default loop detection preference to minimal sensitivity
- Add 0x01 to reserved identity hash prefixes

------

## [v0.0.5] - 04/03/2026

Based on upstream MeshCore dev@3e5522fcded70751c5a06ad1183b3eb1821397fd.

### Features

- Added master time synchronization feature using a network time master to sync radio clocks
- Consensus time sync is now optional and disabled by default (replaced by master time sync)
- Master time sync only accepts timestamps from a specific trusted identity
- Master time sync applies to packets with path length < 8 and timestamps after 2026
- Improved time consensus algorithm with trimmed mean approach for better outlier rejection
- Time sync now distinguishes initial sync (unlimited forward) vs maintenance sync (±60s limit)
- Extended time sync sample collection to accept adverts up to 8 hops (was 4)
- Flood advert filter now applies to all non-CHAT and non-NONE advert types (was REPEATER only)
- Increased time sync sample buffer from 8 to 16 samples
- Improved debug logging with human-readable DateTime formatting

### Build Configuration

- Added `ENABLE_MASTER_TIME_SYNC` build flag (enabled by default)
- Disabled `ENABLE_CONSENSUS_TIME_SYNC` by default (can be re-enabled if needed)

### Devcontainer

- Added Bun feature for development environment
- Changed USB mount from volume to device passthrough
- Added opencode CLI installation

------

## [v0.0.4] - 22/02/2026

Based on upstream MeshCore dev@bbc5f0c11a1fbf613cac4f10525cfe60699c7373.

### Features

- Further logic improvement of the repeater flood adverts limiter,

------

## [v0.0.3] - 21/02/2026

Based on upstream MeshCore dev@bbc5f0c11a1fbf613cac4f10525cfe60699c7373.

### Features

- Fix errors with the repeater flood adverts limiter,

------

## [v0.0.2] - 19/02/2026

Based on upstream MeshCore dev@bbc5f0c11a1fbf613cac4f10525cfe60699c7373.

### Features

- Enable AHTx0 sensors
- Heltec v4 build error fix
- Consensus time sync over the network based on advert data
- Limit repeater flood advert packet forwarding using a probabilistic reduction
- Limit repeater flood adverts to the maintenance window between 02:00 to 06:00

### CLI commands

- `get flood.advert.base`
- `set flood.advert.base <0-1>`: defaults to 0.308f

------

## [v0.0.1] - 13/02/2026

Based on upstream MeshCore dev@3f33455b4d96426b2f8b462b48ff1d4e31de1bf8.

### Features

- Change default configuration to use 433 MHz frequency band
- Configure bridge mode to be disabled by default
- Disable advertising functionality during system initialization
- Disable all sensor features and interfaces except BME280, BMP280 and INA3221
- Enable CLI boosted gain settings for SX126X radio modules (LNA)
- Enforce duty cycle limits using token bucket algorithm
- Implement hardware support for T114 sensor modules
- Neighbours older than 48h will be automatically removed.
- The #portugal region is added and set as flood by default.

### CLI commands

- `get radio.lna`: Gets the SX126X boosted gain status on/off
- `set radio.lna <on|off>`: Sets the SX126X boosted gain status on/off

### Notes

The T114 platform now features I2C sensor compatibility with the following pin configuration:
 1. VCC (3v3)
 2. GND
 3. GPIO8 (SCL)
 4. GPIO7 (SDA)
