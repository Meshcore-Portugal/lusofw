## About MeshCore

MeshCore is a lightweight, portable C++ library that enables multi-hop packet routing for embedded projects using LoRa and other packet radios. It is designed for developers who want to create resilient, decentralized communication networks that work without the internet.

## About lusofw
Lusofw is the official MeshCore firmware distribution tailored specifically for the Portuguese community. This project aims to enhance the user experience with quality-of-life improvements while maintaining compatibility with the upstream MeshCore repository.

### Philosophy

This is not intended to be a hard fork of the upstream repository. Instead, lusofw is:

- A release channel with curated quality-of-life improvements
- A testing ground for features that will eventually be merged upstream
- A community-focused distribution that provides faster access to enhancements

## Differences from upstream

Compared with the upstream MeshCore release that lusofw is based on. Values are for the repeater unless the "Applies to" column says otherwise. Each link goes to the full explanation in [docs/lusofw.md](docs/lusofw.md) or, for the packet filter, in [docs/packet_filter.md](docs/packet_filter.md).

### Changed defaults

| Setting | Upstream | lusofw | Applies to | When |
|---|---|---|---|---|
| [`advert.interval`](docs/lusofw.md#smart-adverts) | `1` (zero-hop advert every 2 min) | `0` (off) | repeater | every upgrade |
| [`flood.advert.interval`](docs/lusofw.md#smart-adverts) | `47` h, counted from boot | `23`: one fixed slot per node in a 23 h UTC window | repeater | every upgrade |
| [`loop.detect`](docs/lusofw.md#loop-detection) | `minimal` | `moderate` | repeater | every upgrade |
| [`path.hash.mode`](docs/lusofw.md#path-hashes) | `0` (1 byte) | repeater: `2` (3 bytes). Companion: `1` (2 bytes) | repeater, companion | repeater: every upgrade. Companion: fresh install |
| [`flood.max`](docs/lusofw.md#defaults-migration) | `64` | `32` | repeater | every upgrade |
| [`flood.max.advert`](docs/lusofw.md#defaults-migration) | `8` | `6` | repeater | every upgrade |
| [`int.thresh`](docs/lusofw.md#interference-threshold-auto-mode) | `0` (off) | `auto` (6 dB over the median floor). Replaces any older saved value | repeater, companion | once |
| [`cad`](docs/lusofw.md#defaults-migration) | `off` | `off`; clears an older saved value | repeater, companion | once |
| [`agc.reset.interval`](docs/lusofw.md#agc-reset) | `0` (off) | `0`; clears an older saved value | repeater, companion (SX1262 boards) | once |
| [`af` / duty cycle](docs/lusofw.md#radio-regulation) | `1.0` (50%) | `9.0` (10%) when located in Europe | repeater | until set by hand |
| [`tx` power](docs/lusofw.md#radio-regulation) | board default | capped at 27, 14 or 10 dBm by EU sub-band | repeater | until set by hand |
| [`txdelay` / `rxdelay` / `direct.txdelay`](docs/lusofw.md#repeater-tiers) | 0.5 / 0.0 / 0.3 | tier 3: 0.3 / 3.0 / 0.1 for nodes with no stored tier | repeater | every boot |
| [Node name](docs/lusofw.md#build-changes) | `repeater`, `Test BBS`, `sensor` | `lusofw-<version>` | repeater, room, sensor | build |
| [Advert on boot](docs/lusofw.md#build-changes) | on | off | repeater, room, sensor | build |
| [GPS](docs/lusofw.md#build-changes) | built into many variants | removed from most variants; kept on ThinkNode M4 and on the Heltec T114, SenseCAP MeshTracker X1, SenseCAP Solar P1, Seeed T1000-E, Wio Tracker L1, ThinkNode M8 and Muzi Base superIO companions | all | build |
| [Sensor drivers](docs/lusofw.md#build-changes) | 14 | AHTx0, BME280, BMP280, INA3221 (+SHTC3 on RAK) | all | build |

"Every upgrade" means the value is reset on each firmware version change and anything you set by hand is lost. "Once" means a one-shot migration; your later changes stick. See [defaults migration](docs/lusofw.md#defaults-migration).

The RS232 and ESP-NOW bridges come from upstream. The nRF52 wireless bridge is a port of an upstream PR, merged after v1.19.0.

### Added behaviour

| Feature | What it does | Applies to |
|---|---|---|
| [Automatic regions](docs/lusofw.md#automatic-regions) | Creates `#europe`, `#pt`, district, macro region and `#pt-433`/`#pt-868` from coordinates or the name prefix | repeater, except STM32WL |
| [Smart adverts](docs/lusofw.md#smart-adverts) | Flood advert at a slot hashed from name and key, ±3 s jitter | repeater |
| [Advert protection](docs/lusofw.md#advert-protection) | Relays each remote repeater's advert at most once per 12 h | repeater |
| [Version in adverts](docs/lusofw.md#version-in-adverts) | Sends a 2-byte lusofw version marker in the `feature 2` field. Names are never shortened for it | all |
| [Mobile repeater filter](docs/lusofw.md#mobile-repeater-filter) | Does not relay flood adverts from repeater keys starting `0x01` | repeater |
| [Packet filter](docs/packet_filter.md) | `set filter <type> deny [flood\|direct]`, `hops <n>` or `rate <soft> <hard>`: per payload type, never relay it, cap the hops of its floods, or allow flood bursts up to a per-period quota. Direct private messages and their ACKs always pass. Off until `set packet.filter on`. `get filter.stats` and the app's telemetry tab show what was dropped and why. More info: [full guide](docs/packet_filter.md), [comparison with upstream](docs/lusofw.md#per-type-forwarding-filter) | repeater |
| [Path hash hop limits](docs/packet_filter.md#hop-limits-by-path-hash-size) | `set flood.max.hash1 <n>` (also `hash2`, `hash3`) caps the hops of flood packets by the hash size of their path. More info: [full guide](docs/packet_filter.md#hop-limits-by-path-hash-size), [comparison with upstream](docs/lusofw.md#per-type-forwarding-filter) | repeater, room server |
| [Unknown neighbour filter](docs/packet_filter.md#unknown-neighbours) (preview, unstable) | `set filter.unknown deny` or `rate <soft> <hard>` blocks or limits floods whose last hop is not in the neighbour list. With `filter.unknown.strict on` it also applies while the list is empty. Off by default, and needs `set packet.filter on` | repeater |
| [Network time](docs/lusofw.md#network-time) | Sets the clock from a trusted, replay-protected timekeeper | repeater |
| [Repeater tiers](docs/lusofw.md#repeater-tiers) | `set tier 0-3` sets the three delay factors for the site | repeater |
| [Duty-cycle window](docs/lusofw.md#duty-cycle-window) | Airtime in any 1 h window stays within the duty cycle; upstream allowed about twice the limit. `set dutycycle` accepts 10-100%. The last 10% of the limit is kept for the node's own packets and direct packets (`set dutycycle.reserve <0-50>`) | all |
| [TX queue expiry](docs/lusofw.md#core-packet-handling) | Drops packets queued longer than 60 s | all |
| [Busy-channel timeout](docs/lusofw.md#busy-channel-timeout) | Keeps waiting when the channel stays busy instead of forcing TX after 4 s; queue expiry still applies. On the bench, TX inside a longer foreign packet went from 18/20 to 0/20 trials (SDR-measured) | all |
| [CAD retry jitter](docs/lusofw.md#core-packet-handling) | Busy-channel retry is random 120 to 360 ms instead of 3 fixed steps | all |
| [Bridged packet SNR](docs/lusofw.md#core-packet-handling) | Packets from a bridge report SNR 0. Upstream reports the SNR of an unrelated earlier packet | repeater, `*_repeater_bridge_*` builds |
| [RSSI listen-before-talk](docs/lusofw.md#noise-floor) | Noise floor is the median of the last 60 s and ignores stale samples, so a carrier of under 30 s doesn't hide inside it; the busy check takes the worst of 3 reads. With `int.thresh` set, the node waits for a non-LoRa carrier to end instead of transmitting over it (12/12 → 0/12 on the bench) | all |
| [Temperature recalibration](docs/lusofw.md#temperature-recalibration) | Recalibrates the radio when the board temperature has moved 5 °C (`set temp.recal on\|off`, on by default); upstream calibrates at boot, on a frequency change or on the `agc.reset.interval` timer (off by default) | boards with an nRF52 or ESP32 and an SX126x or LR11x0 radio |
| [AGC lockup fix](docs/lusofw.md#agc-lockup-fix) | Stops a strong off-channel signal from leaving the receiver deaf. Uses register `0x8A3`; upstream uses `0x8B5`, which received fewer weak packets next to an adjacent carrier on the bench (55/120 against 97/120) | boards with an SX1262 radio |
| [AGC reset fixes](docs/lusofw.md#agc-reset) | The AGC reset checks that the radio woke up and doesn't cut off a packet being received. Upstream's reset can stall the node for several seconds (6/6 → 0/300 on the bench with the worst-case delay forced) | boards with an SX126x radio; LR11x0 for the packet part |
| [AGC reset skipped while receiving](docs/lusofw.md#agc-reset) | With `agc.reset.interval` on, a node that decoded a packet within the last interval skips the reset and keeps its noise floor history. It still resets at least once an hour. Upstream resets on every interval | all |
| [Damaged packet checks](docs/lusofw.md#core-packet-handling) | Drops encrypted packets whose ciphertext isn't a multiple of 16 bytes (the header CRC-flag check is now upstream) | all |
| [Advert location fallback](docs/lusofw.md#location-in-adverts) | With the `share` policy and no GPS fix, adverts use the `set lat` / `set lon` position instead of 0,0 | repeater, room, sensor |
| [Strict CLI numbers](docs/lusofw.md#cli-numbers) | `set flood.max abc` or `256` returns an error. Upstream saves 0, replies `OK` and the repeater stops relaying floods | repeater, room, sensor |
| [Neighbour expiry](docs/lusofw.md#neighbours) | Forgets neighbours not heard for 48 h | repeater |
| [Neighbour SNR average](docs/lusofw.md#neighbours) | Averages the SNR of each neighbour. Floods it relays with 2-byte or 3-byte path hashes also update its SNR and last-heard time | repeater |
| [Neighbour discovery interval](docs/lusofw.md#neighbours) | `set discover.neighbors.interval <hours>` repeats `discover.neighbors` every 6 to 168 h. Off by default | repeater |
| [Board fixes](docs/lusofw.md#board-fixes) | nRF52 DFU register, nRF52 OTA through the bootloader (GDFU recommended), T-LoRa V2.1 phantom button | all nRF52, T-LoRa V2.1 |
| [Flash-erase UF2](docs/lusofw.md#build-changes) | Erases internal and QSPI file systems, then reboots into the UF2 drive for a clean install | supported nRF52 boards |
| [Display](docs/lusofw.md#display) | Portuguese boot logo, LiPo battery curve | boards with a screen |
| [nRF52 wireless bridge](docs/lusofw.md#nrf52-wireless-bridge) | Links nearby nRF52 repeaters over 2.4 GHz, even when their LoRa settings differ | repeater, `*_repeater_bridge_nrf52` builds |

### Links

- Official Portuguese website: https://meshcore.pt
- Online flasher: https://flasher.meshcore.pt
- Original website: https://meshcore.io/
