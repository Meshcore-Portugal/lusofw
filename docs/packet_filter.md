# Packet filter

The packet filter lets a repeater operator choose which packets the repeater relays. You can block a packet type, limit how many hops its floods travel, or limit how many floods are relayed in a given time. You can also limit hops by path hash size, and limit or block floods that arrive from repeaters it does not know.

The filter starts off and has no rules. Until you change it, the repeater relays packets as it did before.

This page explains how each command behaves. For the short reference, see [CLI commands](cli_commands.md#per-packet-type-forwarding-filter-repeater).

## Quick start

Relay group datagrams for 3 hops at most, with a burst of 5 and then one every 4 seconds:

```
set filter grp_data hops 3
set filter grp_data rate 5 20
set packet.filter on
```

Check the rules, then check what they drop:

```
get filter
> packet.filter=on period=60s: grp_data:hops=3 rate=5/20

get filter grp_data
> grp_data: hops=3 rate=5/20 passed=41 dropped=6
```

Go back to no filtering:

```
filter.defaults
```

## Commands

| Command | What it does |
|---|---|
| `set packet.filter on` / `off` | Applies or ignores all type rules. `off` keeps the rules |
| `set filter <type> deny` | Never relays the type, flood or direct |
| `set filter <type> deny flood` | Never relays floods of the type |
| `set filter <type> deny direct` | Never relays direct packets of the type |
| `set filter <type> hops <n>` | Relays floods of the type only below `n` hops |
| `set filter <type> rate <soft> <hard>` | Limits how many floods of the type are relayed per period |
| `set filter <type> rate off` | Removes the rate limit and keeps the hop limit |
| `set filter <type> off` | Removes the whole rule for the type |
| `set filter.period <seconds>` | Sets the period for every rate limit, 10 to 3600. The default is 60 |
| `set filter.unknown deny` | Never relays floods that arrive from an unknown neighbour |
| `set filter.unknown rate <soft> <hard>` | Limits how many of them are relayed per period |
| `set filter.unknown off` | Relays them. This is the default |
| `set filter.unknown.strict on` / `off` | Applies `filter.unknown` even when no neighbour is known. The default is `off` |
| `set flood.max.hash1 <n>` | Limits hops for floods with 1-byte path hashes, 0 to 64 |
| `set flood.max.hash2 <n>` | The same for 2-byte hashes, 0 to 32 |
| `set flood.max.hash3 <n>` | The same for 3-byte hashes, 0 to 21 |
| `filter.defaults` | Removes all rules and limits, and turns the filter off |
| `get packet.filter`, `get filter.period`, `get flood.max.hash1` | Shows one setting |
| `get filter.unknown` | Shows the rule, the number of known neighbours and the counters |
| `get filter` | Shows the switch, the period, an active `filter.unknown` and every type that has a rule |
| `get filter <type>` | Shows one rule and its counters |
| `get filter.stats` | Shows what was dropped and why |
| `clear stats` | Resets the filter counters, along with the other node statistics |

Changes apply at once and survive a reboot. Firmware upgrades keep them.

## How a packet is checked

The repeater makes these checks before it relays a packet. The first check that fails drops the packet, and later checks do not run.

1. `set repeat off` stops all relaying.
2. For floods, `flood.max`, `flood.max.unscoped` and `flood.max.advert`.
3. For floods, `flood.max.hash1`, `hash2` or `hash3`, whichever matches the packet's hash size.
4. For floods, the region rules, then loop detection.
5. For flood adverts, the [mobile repeater filter](lusofw.md#mobile-repeater-filter).
6. If `packet.filter` is `on`, for floods, `filter.unknown`.
7. If `packet.filter` is `on`, the rule for the packet type. For direct packets this is only `deny`. For floods it is `deny`, then `hops`, then `rate`.

This order has some practical results:

- A type rule can only drop more packets. It cannot let through a packet that an earlier check dropped.
- The hash limits work even when `packet.filter` is `off`.
- Only packets that pass every other check use up the rate limit. Duplicates and packets over the hop limit do not count.
- The filter only affects relaying. The repeater always processes and answers packets addressed to it, whatever the rules, and it still sends its own.

## Packet types

| Type | Contents |
|---|---|
| `req` | Request to a node, such as status or telemetry |
| `resp` | Response to a request |
| `txt` | Private message, or a CLI command sent to a remote node |
| `ack` | Delivery confirmation |
| `advert` | A node announcing its name, key and position |
| `grp_txt` | Channel message |
| `grp_data` | Group datagram: application data on a channel, not text |
| `anon_req` | Request from a sender the node may not know yet, such as a login |
| `path` | Return path, which lets later packets go direct instead of flooding |
| `trace` | Route trace that collects the signal level at each hop |
| `multipart` | One packet of a set |
| `control` | Control and discovery |
| `raw` | Custom application packet |

Any type can be sent direct, but nodes do not normally send `advert`, `grp_txt` or `control` with a path. Repeaters relay `trace`, `multipart`, `control` and `raw` only as direct packets, never as floods.

### Floods, direct packets and zero-hop packets

| Packet | What the repeater does |
|---|---|
| Addressed to the repeater | Processes it and does not relay it. The filter is not used |
| Zero-hop: direct, with an empty path | Never relays it, so the filter is not used |
| Flood | Relays it if `deny`, `hops` and `rate` allow |
| Direct, with this repeater next on its path | Relays it unless `deny` or `deny direct` is set for the type |

### Types that need care

A rule for `txt` or `grp_txt` limits what people can send through this repeater.

The repeater always relays direct `txt`, `ack` and `multipart`, so a private message with a known path gets through. If the filter dropped the `ack`, the sender would see a failure and transmit again. `multipart` only carries ACKs. For these three types, `deny` and `deny direct` return an error. `txt` also carries remote CLI commands and their replies, so those get through too.

Floods have no such protection. A node floods the first message to a contact because it does not know the path yet. The answer is a `path` flood that carries the `ack`. If you deny or limit `txt`, `ack` or `path` floods, new conversations through this repeater can fail.

Logins and status requests use `anon_req`, `req`, `resp` and `path`. If you deny them, you may be unable to manage nodes behind this repeater.

## `deny`

```
set filter grp_data deny
set filter grp_data deny flood
set filter grp_data deny direct
```

A rule has a flood side and a direct side. `deny` blocks both, whatever the hop count. `deny flood` and `deny direct` block one side and leave the other as it was.

| Command | Flood side | Direct side |
|---|---|---|
| `deny` | Denied, limits removed | Denied |
| `deny flood` | Denied, limits removed | Unchanged |
| `deny direct` | Unchanged | Denied |
| `hops` or `rate` | Limited, replaces a deny | Unchanged |
| `off` | Open | Open |

After `deny`, a limit reopens floods only:

```
set filter grp_data deny
set filter grp_data hops 3

get filter grp_data
> grp_data: hops=3 rate=off, deny direct passed=0 dropped=0
```

`rate off` does not replace a deny. To open both sides, use `set filter <type> off`.

## `hops`

```
set filter advert hops 4
```

The repeater relays floods of the type only while fewer than `n` repeaters have relayed them. With `hops 4`:

| Repeaters that already relayed it | Result |
|---|---|
| 0, 1, 2 or 3 | Relayed |
| 4 or more | Dropped, counted as `hops` |

`hops 1` relays only floods that no other repeater has relayed yet. Direct packets are never hop-limited, because their path lists the repeaters still ahead and not the ones behind.

Values go from 1 to 64. To block a type, use `deny`. `255` removes the hop limit.

## `rate`

```
set filter grp_data rate 5 20
```

`rate` counts floods only. Direct packets are never rate-limited.

A plain limit would treat a short burst and a constant stream the same way. This one has two values so that it can allow bursts:

- `soft` is the burst. While fewer than `soft` packets were relayed in the last period, the next one goes out at once.
- `hard` is the ceiling. The repeater never relays more than `hard` packets in any period.
- Between the two, the repeater relays one packet every `period / (hard - soft)` seconds. Packets that arrive sooner are dropped, not queued.

With `rate 5 20` and a period of 60 s, the spacing is 60 / (20 - 5) = 4 s. If one packet arrives every second, this happens:

| Time | Relayed |
|---|---|
| 0 to 4 s | 5 packets, one per second (the burst) |
| 5 to 7 s | None. These are dropped as `pace` |
| 8 s, 12 s, 16 s and so on | 1 packet every 4 s |

That gives 18 packets in the first minute and 15 in each minute after it.

### The long-term rate is `hard - soft`

`hard` is a ceiling, not the average. Under constant traffic, the repeater settles at about `hard - soft` packets per period. The numbers below are for a period of 60 s and one packet arriving every second.

| Rule | Burst | Spacing after the burst | First minute | Each later minute |
|---|---|---|---|---|
| `rate 5 20` | 5 | 4 s | 18 | 15 |
| `rate 2 6` | 2 | 15 s | 5 | 4 |
| `rate 3 9` | 3 | 10 s | 8 | 6 |
| `rate 1 2` | 1 | 60 s | 1 | 1 |
| `rate 0 6` | none | 10 s | 6 | about 6 |
| `rate 10 10` | 10 | none, blocked | 10 | 10, as a new burst |

To choose values, decide the burst you want and the long-term rate you want. Set `soft` to the burst and `hard` to the sum of both. For bursts of 3 and then 6 per period, use `rate 3 9`.

Three special cases:

- **Equal values.** `rate 10 10` has no spacing. The repeater relays 10 packets as fast as they arrive, then nothing until the oldest ones are more than a period old.
- **Zero `soft`.** `rate 0 6` allows no burst. Packets are always at least 10 s apart.
- **Large `soft`.** If `soft` is more than half of `hard`, as in `rate 10 12`, bursts come back each time the previous one leaves the period. Keep `soft` at half of `hard` or less for a steady flow.

`rate 0 0` and `rate off` both remove the limit. Values go from 0 to 255, and `soft` cannot be higher than `hard`.

### The period

`filter.period` is one value for all types. It is a sliding window, not a clock minute, so a sender cannot get two bursts by waiting for a new minute to start. The window moves in steps of 1/16 of the period. A packet can therefore count for up to 1/16 longer than the period, which is about 4 s at 60 s.

Each type has its own count. Only floods use it. The counts are in RAM, so a reboot starts a new window.

Use a longer period for packets that should be rare. This allows a burst of 2 adverts and then one every 10 minutes:

```
set filter.period 3600
set filter advert rate 2 8
```

The new period also applies to the rate limits of all other types.

## Combining `hops` and `rate`

One rule can have both limits, and a packet must pass both. The order in which you set them does not matter. Setting one keeps the other.

```
set filter grp_data hops 3
set filter grp_data rate 5 20
set filter grp_data rate off
```

After the last command, the limit of 3 hops is still active.

## Hop limits by path hash size

Each repeater that relays a flood adds a hash of its key to the packet's path. The sender chooses a hash size of 1, 2 or 3 bytes. A 1-byte hash matches 1 in 256 repeaters, so in a large network a long 1-byte path can point to the wrong repeater.

```
set flood.max.hash1 3
```

The repeater then relays 1-byte floods only while fewer than 3 repeaters have relayed them. Floods with 2-byte and 3-byte hashes are not affected.

- These limits apply to every packet type, including `txt` and `grp_txt`.
- They apply to floods only, not to direct packets.
- They work without `set packet.filter on`.
- `set flood.max.hash1 0` stops all 1-byte floods. Nodes that still use 1-byte hashes cannot flood through this repeater.
- The defaults are `64`, `32` and `21`. A path cannot hold more hops than that, so they add no limit.

`flood.max`, `flood.max.unscoped` and `flood.max.advert` still apply, and the lowest limit wins. With `flood.max 10` and `flood.max.hash1 3`, 1-byte floods stop at 3 hops and all others stop at 10.

## Unknown neighbours

> **Preview, unstable.** `filter.unknown` has known problems ([#73](https://github.com/Meshcore-Portugal/lusofw/issues/73), [#74](https://github.com/Meshcore-Portugal/lusofw/issues/74), [#75](https://github.com/Meshcore-Portugal/lusofw/issues/75)), and its commands and behaviour may change in any release. Do not use `deny` on a repeater that others depend on.

```
set filter.unknown rate 5 20
set packet.filter on

get filter.unknown
> rate 5/20 strict=off neighbours=7 passed=41 dropped=6
```

Each repeater that relays a flood adds its hash to the end of the path, so the last hash names the repeater you heard the packet from. The filter looks for that hash in the neighbour list, the one `neighbors` shows. If it is not there, `deny` drops the packet and `rate` counts it against a limit. `rate` works as described above and uses the same `filter.period`. All unknown neighbours and all packet types share one limit. Packets that `deny` or `hops` drops for their type do not use it, but packets that the type's own `rate` drops do.

This keeps distant repeaters that you hear only now and then from using your airtime.

Two kinds of packet always pass, because they do not say who transmitted them:

- Floods with an empty path. These come straight from their sender, for example a companion next to the repeater.
- Direct packets. Their path lists only the hops ahead.

If a packet arrives first from an unknown neighbour and is dropped, the repeater still relays a later copy from a known one. It checks each copy again, so `dropped` counts copies.

### When no neighbour is known

The neighbour list is in RAM and is empty after a reboot. What happens then depends on `filter.unknown.strict`:

| `filter.unknown` | `strict off` | `strict on` |
|---|---|---|
| `off` | Relayed | Relayed |
| `rate` | Relayed | Rate limit applied |
| `deny` | Relayed | Dropped |

With `strict on` and `deny`, the repeater relays no floods from other repeaters until it learns a neighbour. If no neighbour answers, it stays that way.

If `packet.filter` is `on` and `filter.unknown` is not `off`, the repeater sends one `discover.neighbors` request 30 to 60 s after boot. `set discover.neighbors.interval 24` repeats it every 24 hours, which helps if your neighbours rarely advert. Turning the filter on does not send a request, so run `discover.neighbors` yourself.

The list holds repeaters only. A repeater enters it when you hear its advert directly or when it answers `discover.neighbors`, and leaves it after 48 hours of silence. Floods it relays with 2-byte or 3-byte hashes also keep it in the list. Run `neighbors` before you set `deny`, to check that the repeaters you depend on are there. The far end of a bridge counts as a neighbour only after its advert or discovery reply has arrived.

### This is not a security control

Anyone can put any hash in a path. Short hashes also match by accident. With 50 neighbours, about 18% of unknown repeaters using 1-byte hashes pass as known. With 2-byte hashes it is less than 0.1%.

## Examples

**Block group datagrams.**

```
set filter grp_data deny
set packet.filter on
```

**Relay group datagrams as floods only, close to their sender.**

```
set filter grp_data hops 3
set filter grp_data deny direct
set packet.filter on
```

**Keep adverts local and rare.** This relays adverts for up to 4 hops, with a burst of 5 and then 5 per minute.

```
set filter advert hops 4
set filter advert rate 5 10
set packet.filter on
```

`flood.max.advert` also limits the hops of flood adverts. Its default is 8.

**Limit telemetry polling.** Requests and responses have separate counts, so set both.

```
set filter req rate 10 30
set filter resp rate 10 30
set packet.filter on
```

**Limit a busy channel.** This lets a conversation of 10 quick messages through, then one every 3 seconds. The limit counts all channels together.

```
set filter grp_txt rate 10 30
set packet.filter on
```

**Limit 1-byte paths only.** No type rule or switch is needed.

```
set flood.max.hash1 4
```

**Compare with and without the filter.** The rules are kept while the switch is off.

```
set packet.filter off
set packet.filter on
```

**Remove one rule.**

```
set filter advert off
```

## Checking what the filter does

```
get filter.stats
> rx 3/1 pass 1203 deny 0 hops 12 pace 28 hard 2 hash 150/0/0 last: advert hash1 hops=5 12s ago
```

| Field | Meaning |
|---|---|
| `rx 3/1` | Damaged frames dropped on reception: 3 without a header CRC, 1 with a bad encrypted length. See [core packet handling](lusofw.md#core-packet-handling) |
| `pass` | Packets the type filter checked and let through, including types with no rule |
| `deny`, `hops` | Drops by those rules |
| `pace` | Rate drops because the packet came too soon after the last one |
| `hard` | Rate drops because `hard` was reached |
| `hash 150/0/0` | Drops by `flood.max.hash1`, `hash2` and `hash3` |
| `last` | The latest relay drop: type, reason, hop count and age |

`filter.unknown` drops are not in these totals or in the telemetry. They appear in `get filter.unknown`, and in `last` with the reason `unknown`.

If `pace` is high, the bursts are larger than `soft` or the traffic is above the long-term rate. Raise `soft` and `hard` by the same amount to allow larger bursts. Raise only `hard` to allow more traffic over time.

While `packet.filter` is `off`, the type filter counts nothing. The `rx` and `hash` counters still work. A reboot or `clear stats` resets all of them.

### Telemetry

The repeater adds these values to its telemetry when an administrator requests it. They appear in the app's Telemetry tab. Other users do not receive them. The channels have no names, so use this table:

| Channel | Value | Cayenne LPP type |
|---|---|---|
| 64 | Type filter drops: `deny` + `hops` + `pace` + `hard` | generic sensor |
| 65 | Type filter passes | generic sensor |
| 66 | Drops as a percentage of the packets checked | percentage |
| 67 | Damaged frames dropped on reception | generic sensor |
| 68 | `deny` drops | generic sensor |
| 69 | `hops` drops | generic sensor |
| 70 | Rate drops: `pace` + `hard` | generic sensor |
| 71 | `flood.max.hash1/2/3` drops | generic sensor |

Counters are sent as 4-byte floats, which are exact up to 16,777,216.

## Resetting

`filter.defaults` applies these values at once, without a reboot:

- `packet.filter off`
- no rule for any type
- `filter.unknown off`, `filter.unknown.strict off`
- `filter.period 60`
- `flood.max.hash1 64`, `flood.max.hash2 32`, `flood.max.hash3 21`

Your rules are lost. The counters are kept.

## Error messages

A command that fails changes nothing.

| Reply | Cause |
|---|---|
| `Error, unknown packet type` | The type is not in the table above |
| `Error, must be 1-64 or 255` | Bad `hops` value |
| `Error, direct txt is always relayed` (or `ack`, `multipart`) | `deny` or `deny direct` on a protected type |
| `Error, trace is never flooded` (or `multipart`, `control`, `raw`) | A flood rule on a type that only travels direct |
| `Error, must be soft <= hard, 0-255` | Bad or missing `rate` value |
| `Error, must be 10-3600 seconds` | Bad `filter.period` value |
| `Error, max 64` (or `32`, `21`) | Bad `flood.max.hash1`, `hash2` or `hash3` value |
| `Error: filter.unknown off\|deny\|rate <soft> <hard>` | Bad `filter.unknown` value |
| `Error, must be on or off` | Bad `filter.unknown.strict` value |
| `Error: unsupported` | `filter.unknown` on a node that is not a repeater |
| `Error: filter <type> off\|deny [flood\|direct]\|hops <n>\|rate <soft> <hard>\|rate off` | Unknown or missing action |

## Where it applies

The type filter runs on repeaters. Room servers accept the same commands, except `filter.unknown`, but they only apply the `flood.max.hash1/2/3` limits.

The build flag is `LUSOFW_PACKET_FILTER`, on by default. Without it, the commands do not exist. The code is in `src/lusofw/PacketFilter.h`, and the settings are saved in `prefs.json` under `repeat`.
