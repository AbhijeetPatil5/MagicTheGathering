# MTG Mobile Engine — Design Document

**Version:** 1.0  
**Last updated:** June 2026  
**Repository:** `MagicTheGathering`  
**Status:** Authoritative architecture, implementation, and learning reference

Development hardware lives in [HARDWARE.md](HARDWARE.md) (optional). Everything below is **platform-agnostic** unless noted.

---

## Table of Contents

1. [Vision, Scope, and Nomenclature](#1-vision-scope-and-nomenclature)
2. [Minimum Capability Requirements](#2-minimum-capability-requirements)
3. [System Architecture](#3-system-architecture)
4. [Cross-Cutting Infrastructure](#4-cross-cutting-infrastructure)
5. [Rules Engine Architecture](#5-rules-engine-architecture)
6. [Rules and Card Data Sources](#6-rules-and-card-data-sources)
7. [Network and Multiplayer](#7-network-and-multiplayer)
8. [Interface Contracts](#8-interface-contracts)
9. [Data and Asset Pipeline](#9-data-and-asset-pipeline)
10. [Memory Model and State Representation](#10-memory-model-and-state-representation)
11. [Technology Stack](#11-technology-stack)
12. [Build Roadmap](#12-build-roadmap)
13. [Performance and Concurrency](#13-performance-and-concurrency)
14. [Latency and Bandwidth Budget](#14-latency-and-bandwidth-budget)
15. [Testing and Determinism Strategy](#15-testing-and-determinism-strategy)
16. [Legal and Distribution](#16-legal-and-distribution)
17. [Glossary, AI Tutor Protocol, and Document History](#17-glossary-ai-tutor-protocol-and-document-history)

---

## 1. Vision, Scope, and Nomenclature

### Product Vision

A cross-platform (Android + iOS) Magic: The Gathering client built around a shared **C++ rules and state core**. Players build decks locally, connect peer-to-peer over Wi-Fi or cellular, and play with card art available offline. The product serves two audiences over time: friends who want a trusted tabletop simulator now, and players who want fully automated rules enforcement for serious 1v1 play later.

### Two Product Modes (build in this order)

| Mode | Description | Gate milestone |
|------|-------------|----------------|
| **Sandbox MVP** | Cockatrice-like trusted play: manual zone moves, life tracking, free-form card arrangement. The action pipeline exists; validation is bypassed ("God Mode"). | **M12** |
| **Automated Play** | Engine enforces comprehensive rules, priority, state-based actions, and continuous-effect layers. Required for ranked/competitive modes. | **M35** |

Sandbox MVP is milestone **M12**. Automated Play is milestone **M35**.

### Multiplayer Scope

| Phase | Scope |
|-------|-------|
| Phases 1–8 | **1v1 only** (Standard/Duel-style) |
| Phase 9+ | Commander zones, 100-card decks, then 2–4 player lockstep |

Commander and multi-player lockstep are deferred because priority and auto-yield complexity scale poorly on mobile networks.

### Nomenclature

| Term | Meaning | Example |
|------|---------|---------|
| **Phase** | Roadmap stage grouping milestones | Phase 5 = Rules Skeleton |
| **Milestone** | One deliverable with acceptance tests | M11 = TCP lockstep sync |
| **Tier** | Technology complexity ceiling (not schedule) | Tier 1 = TCP lockstep; Tier 2 = ENet |
| **God Mode** | Validator disabled; sandbox commands always accepted | Phase 3 default |
| **Synced state** | Integer-only game state replicated via lockstep | Zones, life, counters |
| **Presentation state** | Local-only UI data never hashed or transmitted | Card drag positions, animations |

### Design Constraints (do not assume otherwise)

| Claim | Fact |
|-------|------|
| MTGJSON provides executable card logic | **False** — oracle text and metadata only; requires separate effect bytecode |
| A plug-and-play MTG rules engine exists for C++ | **False** — Forge/XMage are Java; CR is reference text, not executable code |
| P2P lockstep hides opponent hand/library | **False** — both peers hold full state; acceptable for sandbox, insufficient for ranked |
| `memcpy` + xxHash over the arena guarantees cross-platform determinism | **False** — padding, dead slots, and float usage break this |
| 4–5 GB APK is viable on iOS TestFlight | **Partial** — sideload/thumbdrive OK; App Store limits differ |
| Full comprehensive rules in C++ is a few-month task | **False** — multi-year effort; phased card/format support is mandatory |
| Upscaling MQ card images restores HD detail | **False** — HD must be fetched or bundled separately |

---

## 2. Minimum Capability Requirements

| Role | Minimum capability |
|------|-------------------|
| **Device** | ARM64; Android 10+ or iOS 15+; ≥ 4 GB RAM |
| **Storage** | ≥ 8 GB free (16 GB recommended with HD cache headroom) |
| **Network** | Wi-Fi or stable cellular for match sync; internet optional for HD asset upgrade |
| **Distribution** | Primary: sideload APK/IPA via thumbdrive or cloud link; app stores optional later |
| **Legal posture** | Fan project; no Wizards branding; community data sources with attribution |

Deck lists and card identity: JSON deck files referencing MTGJSON UUIDs — not hardcoded in engine code.

---

## 3. System Architecture

### Layer Stack

```text
L6 Presentation  — UI, gestures, card rendering, animations, audio
L5 Session       — Lobby, deck select, match lifecycle, settings
L4 Rules         — Turn structure, stack, priority, SBAs, combat, layers
L3 Simulation    — Command dispatch, event bus, state projection, replay
L2 State         — ECS component stores, arenas, entity registry, zones
L1 Network       — Lockstep transport, sync, desync recovery
L0 Platform      — JNI/ObjC++ bridge, filesystem, GPU, HTTP worker
```

**Synced game state** (integer-only, deterministic) is strictly separated from **presentation state** (float positions, animation phase, texture handles). Only synced state participates in lockstep and semantic digests.

### Data Flows

| Flow | Direction | Payload |
|------|-----------|---------|
| Game commands | Peer ↔ Peer | `CommandFrame` + sequence + pre-apply digest |
| Card catalog | Local static arena | Read-only `cards.mtgpack` |
| Card images MQ | Local bundle | Pre-bundled WebP (~150 KB/card) |
| Card images HD | Scryfall/CDN → disk cache | On-demand fetch, LRU eviction |
| Replay | Local disk | Command log + keyframes |
| Comprehensive Rules | Build-time fetch | Parsed CR JSON for dev reference |

### Architecture Overview

```mermaid
flowchart TB
  subgraph ui [L6_Presentation]
    Render[CardRenderer]
    Input[InputController]
  end
  subgraph session [L5_Session]
    Lobby[LobbyManager]
    Match[MatchController]
  end
  subgraph rules [L4_Rules]
    Turn[TurnStructureFSM]
    Stack[StackManager]
    Proj[StateProjector_L613]
  end
  subgraph sim [L3_Simulation]
    Cmd[CommandProcessor]
    Bus[EventBus]
    Replay[ReplayEngine]
  end
  subgraph state [L2_State]
    ECS[ComponentStores]
    Arena[TransientArena]
  end
  subgraph net [L1_Network]
    Lock[LockstepSession]
    Sync[SyncValidator]
  end
  Input --> Cmd
  Cmd --> ECS
  Cmd --> Bus
  Bus --> Stack
  Stack --> Turn
  Turn --> ECS
  Lock --> Cmd
  Sync --> ECS
  Match --> Lock
  Render --> ECS
  Render --> Proj
```

### Command Lifecycle

```text
UI gesture
  → ActionBuilder (local proposal)
  → Validator (skipped in God Mode)
  → GameCommand appended to event log
  → LockstepSession transmits frame to peer
  → CommandProcessor::apply()
  → EventBus emits discrete events
  → SBAs / triggered abilities / stack resolution
  → SyncValidator computes semantic digest
  → Presentation layer reads projected view
```

Transform tree (conceptual — break down the match into **MatchFrame** → **PlayerFrame** → **ZoneFrame** → **CardEntity**. Presentation layout is stored per-client under `PlayerFrame` and is never synced unless explicitly promoted to a synced layout command in a future feature.

---

## 4. Cross-Cutting Infrastructure

Built in **Phase 2** (M6–M8) before rules complexity.

### Unified Time Domain

Monotonic `timestamp_ns` (`std::chrono::steady_clock`) stamped on every command and replay frame for debug correlation. **Not** used for rules timing (the game uses turn/step state, not wall clock).

```text
Input → Validate → Log → Apply → EventBus → SBA → Digest → Render
```

### Configuration

`config/config.yaml` — HD cache cap, auto-yield defaults, network port, keyframe interval, log level, Scryfall rate limit.

### Record / Replay / Simulation

| Module | Role |
|--------|------|
| `MatchRecorder` | Append-only command log + periodic keyframe blobs |
| `ReplaySession` | Drives `CommandProcessor` from disk without network |
| `DeterminismHarness` | Headless desktop runner; compares digests across platforms |
| `BenchmarkRunner` | Batch replay → CSV (digest time, arena usage, command count) |

Simulation = full engine pipeline without GPU or network attached.

### Repository Layout

```text
MagicTheGathering/
├── core/                    # Pure C++20; no OS headers in public API
│   ├── engine/              # Arenas, ECS, command processor, replay
│   ├── rules/               # Turn FSM, stack, combat, layers, validators
│   ├── cards/               # CardDef loader, effect interpreter
│   ├── network/             # ITransport, lockstep, sync
│   └── serialization/       # Command codec, state digest
├── platform/
│   ├── android/             # Gradle, JNI, Kotlin shell
│   └── ios/                 # Xcode, Swift/ObjC++ bridge
├── tools/
│   ├── mtgjson_import/      # Python: MTGJSON → .mtgpack + art manifest
│   ├── card_compiler/       # Effect DSL → binary card logic
│   ├── cr_import/           # Comprehensive Rules text → rules_index.json
│   └── forge_transpile/     # Optional: Forge script → DSL bytecode
├── assets/
│   ├── mq/                  # Bundled medium-quality card images
│   └── frames/              # Shared UI chrome (optional)
├── config/
├── docs/DESIGN.md
├── docs/HARDWARE.md
├── docs/DISTRIBUTION.md
└── CMakeLists.txt
```

---

## 5. Rules Engine Architecture

This section defines the executable rules machinery. **Card-specific effects** are data-driven (§5.6); **structural rules** (turns, stack, SBAs, layers) are always implemented in C++.

### 5.1 Turn Structure FSM

Implement Comprehensive Rules §500–514 as an explicit finite state machine. Each step emits a `StepEntered` event; state-based actions run at mandated checkpoints.

```text
BeginningPhase
  UntapStep        → untap all permanents controlled by active player
  UpkeepStep       → triggers, priority, SBAs
  DrawStep         → active player draws (skipped on first turn of two-player game)
MainPhase1         → priority, SBAs between actions
CombatPhase
  BeginningOfCombatStep
  DeclareAttackersStep
  DeclareBlockersStep
  CombatDamageStep   → first-strike pass optional (M22+)
  EndOfCombatStep
MainPhase2
EndingPhase
  EndStep
  CleanupStep        → discard to hand size, remove damage, "until end of turn" expiry
```

**Turn-based actions** (CR 703) fire automatically on step entry (e.g., untap at untap step). They do not use the stack.

The FSM stores: `active_player_id`, `turn_number`, `phase`, `step`, `first_player_id`, `extra_turns_pending`, `combat_state` (attackers declared, blockers declared, damage assigned).

### 5.2 Action Pipeline (Single Pipeline, Two Enforcement Modes)

```text
UI Proposal → ActionBuilder → [Validator if !GodMode] → GameCommand → EventLog → Apply → EventBus → SBAs/Triggers
```

| Mode | Validator | Accepted commands |
|------|-----------|-------------------|
| **God Mode (Sandbox)** | Stubbed; always `Valid` | `ChangeZone`, `AdjustCounter`, `AdjustLife`, `SetMarker`, `PassTurn` |
| **Automated** | Full legality | `CastSpell`, `ActivateAbility`, `DeclareAttackers`, `DeclareBlockers`, `AssignDamage`, `PassPriority`, … |

**Critical rule:** Phase 1 does **not** bypass the pipeline. Sandbox commands are real `GameCommand` opcodes handled by `CommandProcessor::apply()`. God Mode only skips the validator.

`ActionBuilder` runs locally: tap lands, select targets, compute mana cost from projected state, preview total cost, then emit one macro-command when the player confirms.

### 5.3 Stack and Priority

**Stack:** LIFO array of `StackObject` entries in the transient arena. Each entry holds: source entity, controller, ability/spel ID, targets, mana spent, resolve callback (effect bytecode PC).

**Priority FSM:**

```text
ActivePlayerHasPriority → (cast/activate/ pass) → NextPlayerHasPriority → … → AllPassed → ResolveTopOfStack
```

**Smart Auto-Yield:** Before prompting the human, the engine checks:

1. Does the player have any legal cast, activate, special action, or mana ability?
2. Is a stop set at current step/phase (player-configurable stops)?
3. Is "hold priority" toggled for this action window?

If none apply, emit `PassPriority` automatically without network round-trip delay. Auto-yield reduces typical turns from hundreds of priority passes to single digits.

**Simultaneous pass tie-break:** When both players pass at the same step with an empty stack, advance phase. When both pass with stack non-empty, resolve top. If network frames arrive same sequence index from both peers, **host player wins** tie-break (lowest `player_id` designated host at match start).

### 5.4 State-Based Actions

Run CR §704 checklist in a loop until no actions fire:

```text
while sba_made_changes:
    check legend rule (704.5j)
    check lethal damage / zero toughness (704.5f–g)
    check planeswalker loyalty zero (704.5i)
    check aura attachment legality (704.5m–n)
    … ordered per CR
    emit ZoneChange events for each SBA
    process triggers generated (may add to stack)
```

SBAs run:

- After each `CommandProcessor::apply()` completes
- Before each priority pass
- After each stack object resolves

### 5.5 Continuous Effects — Rule 613 Projection

**Stateless projection:** base ECS components are never mutated by continuous effects.

| Store | Contents |
|-------|----------|
| **Base state** | Printed P/T, counters, zone, flags, `CardRef` |
| **ContinuousEffect list** | Source entity, layer, duration, effect opcode, static params |
| **Projected cache** | Per evaluation frame; invalidated on any base or effect list change |

**Projection pipeline** (CR §613 sublayers):

```text
Layer 1  Copy effects, face-down status, mutate
Layer 2  Control-changing
Layer 3  Text-changing
Layer 4  Type-changing
Layer 5  Color-changing
Layer 6  Ability-adding / removing
Layer 7  Power/toughness
  7a  Characteristic-defining abilities
  7b  Set P/T (e.g., Humility)
  7c  Counter modifications (+1/+1)
  7d  Continuous modifications (Giant Growth)
  7e  Switch power and toughness
```

`StateProjector::project(entity_id) → ProjectedView` returns effective types, colors, keywords, P/T, and ability set. UI and combat always query projected views, never raw base stats (except for counters stored in base state).

**Dependency handling:** Effects that depend on other objects' characteristics use last-known dependency order within the layer; full CR 613.7 loop detection is implemented in Phase 7 (M32).

### 5.6 Card Logic — Three-Layer Data Model

| Layer | Source | Contents |
|-------|--------|----------|
| **Catalog** | MTGJSON import | Names, mana costs, types, oracle text, legality, Scryfall IDs |
| **Effect bytecode** | Custom DSL compiled at build time | Triggers, activated abilities, ETB effects as opcode sequences |
| **Overrides** | C++ `CardBehavior` registry | Cards that cannot be expressed in DSL (~5–10% of catalog) |

**DSL principles:**

- No embedded Lua or other VM in the hot path
- Opcodes are deterministic, integer-only, bounded operand stack (max depth 32)
- Reference Forge/XMage for *coverage patterns*, not code port
- Optional `forge_transpile` tool maps subset of Forge `cardsfolder` syntax to DSL (see §6)

Example opcode categories: `DEAL_DAMAGE`, `DRAW_CARDS`, `CREATE_TOKEN`, `DESTROY`, `ADD_COUNTER`, `SEARCH_LIBRARY`, `MODIFY_PT_UNTIL_EOT`, `GAIN_ABILITY_UNTIL_EOT`.

### 5.7 Card Support Tiers (Phased Automation)

| Tier | Milestone | Coverage |
|------|-----------|----------|
| T0 Sandbox | M12 | No legality; any card as generic object with name and art |
| T1 Vanilla | M20 | Creatures, lands, auras without triggers |
| T2 Standard subset | M28 | ~200 cards: combat tricks, burn, card draw |
| T3 Full Standard | M35 | Complete Standard-legal set for target season |
| T4 Extended | M40+ | Commander staples, multi-zone complexity |

### 5.8 Event Bus

Synchronous observer pattern. Cards register trigger subscriptions on ETB; deregister on zone change.

| Event type | Example subscribers |
|------------|---------------------|
| `ZoneChanged` | "Whenever a creature enters the battlefield" |
| `DamageDealt` | "Whenever you deal combat damage" |
| `SpellCast` | "Whenever an opponent casts a spell" |
| `StepEntered` | "At the beginning of upkeep" |

On event emission, collect matching registrations, check intervening-if conditions against projected state, put triggered abilities on stack in APNAP order (CR 603.3b).

Polling every entity on every transition is forbidden — O(N) per event is unacceptable on mobile.

---

## 6. Rules and Card Data Sources

**There is no plug-and-play rules engine for C++.** This section documents what exists online, what can be imported, and what must still be implemented.

### 6.1 What Exists Online

| Source | URL / location | Format | Useful for |
|--------|----------------|--------|------------|
| **Comprehensive Rules** | [magic.wizards.com/en/rules](https://magic.wizards.com/en/rules) | Plain text (~900 KB) | Authoritative reference; parse to JSON index |
| **Academy Ruins API** | [api.academyruins.com](https://api.academyruins.com/docs) | CR as structured JSON + diffs | Build-time rules index, dev lookup |
| **MTGJSON** | [mtgjson.com](https://mtgjson.com) | JSON bulk files | Card catalog, identifiers, oracle text |
| **Scryfall** | [scryfall.com/docs/api](https://scryfall.com/docs/api) | REST + bulk | Art URLs, rulings, search |
| **Forge `cardsfolder`** | [Card-Forge/forge](https://github.com/Card-Forge/forge) | Plaintext per-card scripts | ~25k scripted cards; Java engine only |
| **XMage** | XMage project | Java classes per card | Reference implementations; not portable |

### 6.2 What Is NOT Available

| Expectation | Reality |
|-------------|---------|
| Download executable rules engine | Does not exist for C++ or as a standalone library |
| MTGJSON includes card effect programs | Oracle text only — must compile to bytecode |
| Comprehensive Rules as runnable code | Legal prose; you implement CR §500–900 in C++ |
| Zero-code card support | Impossible for full catalog; phased scripting required |

### 6.3 Recommended Integration Strategy

```text
┌─────────────────────────────────────────────────────────────┐
│  MUST CODE IN C++ (multi-year core)                         │
│  Turn FSM, stack, priority, SBAs, combat, layers, targeting │
└─────────────────────────────────────────────────────────────┘
                              ▲
                              │ implements
┌────────────────────────────────────────────────────────────┐
│  BUILD-TIME DATA (import / transpile)                      │
│  MTGJSON → cards.mtgpack                                   │
│  CR text → rules_index.json (dev reference + tests)        │
│  Forge scripts → DSL bytecode (optional, Phase 6+)         │
│  Manual DSL + C++ overrides for gaps                       │
└────────────────────────────────────────────────────────────┘
```

**Tier A — Import as-is (high value, low effort):**

- **MTGJSON** for all card metadata and deck building
- **Comprehensive Rules text** parsed to `rules_index.json` keyed by rule number (e.g., `"704.5f"`) for unit test citations and AI-assisted development
- **Scryfall** for art URLs and card images

**Tier B — Transpile with tooling (medium effort, large card coverage):**

- **Forge card scripts** (`res/cardsfolder/*.txt`) use a mature domain-specific language (`T:` triggers, `A:` abilities, `SVar:` chains). A build-time `forge_transpile` tool can map common patterns to this engine's DSL bytecode without porting Forge's Java runtime.
- Start with simple cards (vanilla creatures, basic burn) to validate the transpiler; fall back to manual DSL or C++ override for unsupported patterns.
- XMage source is reference-only — class-per-card Java does not transpile cleanly.

**Tier C — Always manual (unavoidable):**

- Structural rules engine (§5.1–5.5)
- ~5–10% of cards with unique mechanics (e.g., `Panglacial Wurm`, `Teferi`s Realm`)
- Format-specific rules (Commander, partner, companion)

### 6.4 Comprehensive Rules Import Pipeline

Build-time tool `tools/cr_import/`:

```text
fetch MagicCompRules.txt (Wizards CDN or Academy Ruins API)
  → parse into rules_index.json
  → { "704.5f": { "text": "...", "parent": "704.5" }, ... }
  → glossary_index.json
```

Used for:

- Linking engine behavior to CR citations in tests (`EXPECT_SBA fires per CR 704.5f`)
- Developer lookup overlay in debug builds
- **Not** interpreted at runtime as executable logic

### 6.5 Minimizing Hand-Coded Card Logic

| Approach | Reduces card authoring? | Reduces rules engine coding? |
|----------|-------------------------|------------------------------|
| MTGJSON import | Metadata only | No |
| CR JSON index | No | No (reference only) |
| Forge transpiler | **Yes** (~25k scripts exist) | No |
| Custom DSL + compiler | **Yes** (for new sets) | No |
| C++ `CardBehavior` overrides | No | No |
| Embedding Forge Java via JNI | Theoretically | **Avoid** — non-deterministic, heavy, defeats C++ core purpose |

**Bottom line:** You can minimize *per-card* coding by transpiling Forge scripts and using MTGJSON for data, but the **rules engine itself must be implemented**. Budget Phases 5–8 accordingly.

---

## 7. Network and Multiplayer

### 7.1 Model: Deterministic P2P Lockstep (1v1)

Both peers load identical deck lists and a shared `match_seed` before the first command. Each peer executes the same command stream and must reach identical synced state.

| Aspect | Sandbox (M12+) | Ranked (M34+, optional) |
|--------|----------------|-------------------------|
| Hidden information | Both peers hold full state (trusted) | Requires server-authoritative or encrypted hand model |
| Cheat resistance | None by design | Digest audit + optional relay |
| Deck validation | Honor system | Format legality checker |

**Migration path for ranked:** optional lightweight relay server holds encrypted hand zones and only releases cards to opponents when rules demand (e.g., reveal, discard to random). Out of scope until M34.

### 7.2 Transport

| Tier | Milestones | Implementation |
|------|------------|----------------|
| **Tier 1** | M11+ | TCP, length-prefixed frames, `TCP_NODELAY` |
| **Tier 2** | M38+ | ENet reliable channel for commands; unreliable for chat/emotes |
| **Tier 3** | Future | Optional relay for NAT traversal |

Abstract behind `ITransport` — core never calls sockets directly.

### 7.3 Wire Protocol

Versioned frame header + variable-length typed payload (max 4 KB):

```cpp
struct CommandFrameHeader {
    uint32_t magic;              // 'MTGC'
    uint16_t protocol_version;   // 1
    uint16_t payload_type;       // CastSpell, PassPriority, ...
    uint32_t sequence;           // monotonic command index
    uint32_t player_id;
    uint64_t pre_apply_digest;   // semantic hash BEFORE this command
    uint32_t payload_size;
};
// payload follows header
```

Payload types include: `ChangeZone`, `AdjustLife`, `AdjustCounter`, `PassPriority`, `CastSpell`, `ActivateAbility`, `DeclareAttackers`, `DeclareBlockers`, `AssignCombatDamage`, `PassTurn`, `Concede`.

### 7.4 Sync Validation — Semantic State Digest

**Do not** hash raw arena bytes. Build a canonical buffer:

1. Collect all live entities (generation matches slot).
2. Sort by `(zone_type, controller_id, zone_index, entity_index)`.
3. Serialize integer fields only: zone, owner, controller, card ref, counters, player life, turn state, stack depth, effect count.
4. xxHash64 the canonical buffer → `pre_apply_digest`.

Exclude: presentation components, padding, dead slots, pointer addresses, floats.

**On mismatch:**

1. Halt gameplay; show desync error with command index.
2. Host serializes LZ4-compressed synced component arrays + log offset.
3. Client replaces synced state, replays from snapshot offset.
4. Log incident for determinism harness triage.

**Float ban:** synced state uses integers exclusively. Card layout for drag-and-drop is presentation-only (local). If layout sync is ever required, use fixed-point millipixels (`int32_t`).

### 7.5 Connection Establishment

| Phase | Method |
|-------|--------|
| M11 | Manual IP + port |
| M16 | Persist last host; QR code deck + IP |
| M38 | mDNS/Bonjour LAN discovery |

NAT relay is optional future work.

### 7.6 Lockstep Session Flow

```text
Host listens → Client connects → exchange ProtocolHello (version, deck hash)
  → both build x0 (shuffle with match_seed → identical library order)
  → host sends first command slot
  → loop: apply command when sequence == expected
         verify digest matches peer's pre_apply_digest in frame
         increment sequence
```

---

## 8. Interface Contracts

Swappable backends — pipeline code never calls vendor APIs directly.

```cpp
class ITransport {
public:
    virtual ~ITransport() = default;
    virtual bool connect(const char* host, uint16_t port) = 0;
    virtual void disconnect() = 0;
    virtual bool send(const CommandFrameHeader& hdr, const uint8_t* payload) = 0;
    virtual bool poll(CommandFrameHeader& hdr, std::vector<uint8_t>& payload) = 0;
};

class IAssetStore {
public:
    virtual AssetHandle resolve_mq(CardId id) = 0;
    virtual void queue_hd_fetch(CardId id) = 0;
    virtual TextureState get_texture_state(CardId id) const = 0;
};

class IRenderer {
public:
    virtual void draw_zone(ZoneId zone, const std::vector<LayoutHint>& cards) = 0;
    virtual void draw_stack(const std::vector<StackEntryView>& stack) = 0;
    virtual void draw_hud(const MatchHudView& hud) = 0;
};

class ICardCatalog {
public:
    virtual const CardDef* find_by_uuid(const char* uuid) const = 0;
    virtual const CardDef* find_by_set_number(const char* set, const char* number) const = 0;
};

class ICommandSink {
public:
    virtual ValidationResult submit(const GameCommand& cmd) = 0;
    virtual uint64_t current_digest() const = 0;
    virtual uint32_t command_count() const = 0;
};

class IMatchView {
public:
    virtual ProjectedView project_entity(EntityId id) const = 0;
    virtual std::span<const EntityId> entities_in_zone(ZoneKey key) const = 0;
    virtual TurnState turn_state() const = 0;
};
```

Supporting types: `MatchSnapshot`, `ReplayCursor`, `ValidationResult { ok, error_code, cr_citation }`, `ProjectedView`, `LayoutHint`.

---

## 9. Data and Asset Pipeline

### 9.1 MTGJSON Import

Build-time Python tool `tools/mtgjson_import/`:

```text
download AllPrintings.json (or per-set files)
  → emit cards.mtgpack (columnar binary)
  → emit art_manifest.json
```

`cards.mtgpack` layout:

- String pool (names, type lines, oracle text)
- Fixed record per printing: `{ uuid, set, number, mana_cost_idx, types_mask, scryfall_id_idx, ... }`
- Loaded into static arena at app start (~50–100 MB)

### 9.2 Card Image Strategy

| Tier | Source | Size | When |
|------|--------|------|------|
| **MQ bundled** | Pre-built WebP in APK/IPA | ~150 KB/card | Always available offline |
| **HD cached** | Scryfall CDN | ~1.5–2 MB/card | Background fetch when online |

- Base install: ~25k MQ images ≈ **4–5 GB** (thumbdrive distribution)
- HD LRU disk cache: default **2 GB cap** (configurable)
- Rate limit: **≤ 8 req/s** to Scryfall; dedupe by Scryfall ID
- Preload deck list at match start on worker thread; MQ visible immediately

**Hot-swap rendering:**

```cpp
struct TextureSlot {
    GpuTexture* mq_handle;
    GpuTexture* hd_handle;   // null until fetch completes
    enum { MQ_ONLY, HD_LOADING, HD_READY } state;
};
// main thread atomic swap hd_handle when decode completes
```

### 9.3 Updates

| Content | Mechanism |
|---------|-----------|
| Engine + catalog + MQ bulk | Full APK/IPA replacement (primary) |
| Catalog + MQ only (future) | OTA delta — Phase 10 optional |

### 9.4 Deck Format

```json
{
  "name": "Azorius Control",
  "format": "standard",
  "main": [{ "uuid": "...", "count": 4 }],
  "sideboard": [{ "uuid": "...", "count": 2 }]
}
```

---

## 10. Memory Model and State Representation

### 10.1 Entity-Component-System

**Entity:** 64-bit generational ID — high 32 bits = generation, low 32 bits = slot index.

When an entity changes zones (CR 400.7), increment generation at slot; stale IDs fail validation.

**Components:** POD structs in contiguous arrays; no pointers, no virtual functions.

```cpp
struct ZoneComponent {
    uint8_t zone_type;
    uint8_t controller_id;
    uint8_t owner_id;
    uint32_t zone_index;
};

struct PowerToughnessBase {
    int16_t base_power;
    int16_t base_toughness;
    int16_t damage_marked;
};
```

### 10.2 Component Categories

| Category | Synced? | Examples |
|----------|---------|----------|
| Core | Yes | `ZoneComponent`, `OwnerComponent`, `CardRefComponent` |
| Stats | Yes | `PowerToughnessBase`, `CounterComponent`, `ManaPool` |
| Rules transient | Yes | `StackObjectComponent`, `ContinuousEffectComponent`, `TriggerRegistration` |
| Presentation | **No** | `LayoutComponent`, `AnimationComponent`, `TextureBinding` |

### 10.3 Master State Matrix + Zone Indices

All entities live in flat component arrays (max **2048** active).

**Secondary derived indices:** per-zone sorted entity ID lists updated incrementally on zone change — O(1) amortized update, O(k) iteration for zone size k. Never full-scan 2048 slots to render a 7-card hand.

### 10.4 Dual Arenas

| Arena | Size | Lifetime | Contents |
|-------|------|----------|----------|
| **Static** | ~50–100 MB | App lifetime | `cards.mtgpack`, string pools |
| **Transient** | ~64 MB | Match lifetime | Entities, stack, effects, triggers |
| **Keyframe ring** | ~20 MB | Match lifetime | 3–5 snapshots every N commands |

Allocation = bump pointer increment. Match reset = `arena.reset()`.

### 10.5 Event Sourcing

- `x0` = post-mulligan setup state
- Append-only command log with monotonic sequence
- Keyframe every **N = 20** commands (configurable)
- Rollback: load nearest keyframe ≤ target index, replay forward
- UI undo (sandbox): replay to `command_count - 1`

### 10.6 Semantic Digest Algorithm

```text
canonical_digest(state):
  buf = empty
  for entity in sorted_live_entities(state):
    append(buf, entity.zone, entity.owner, entity.controller)
    append(buf, entity.card_ref, entity.counters, entity.flags)
    append(buf, entity.generation)
  append(buf, state.player_life[])
  append(buf, state.turn_fsm_packed)
  append(buf, state.stack_count, state.effect_count)
  return xxhash64(buf)
```

Presentation components are never appended.

---

## 11. Technology Stack

| Area | Choice | Notes |
|------|--------|-------|
| Language | C++20 | `-fno-fast-math`; no float in synced state |
| Build | CMake ≥ 3.20 | Desktop target for CI; FetchContent for deps |
| Android | NDK r26+, Kotlin, JNI | Core as `libmtg_core.so` |
| iOS | Swift + ObjC++ | Core as static `libmtg_core.a` |
| Graphics | bgfx or GLES 3.0 | Cross-platform; decide at M4 |
| Image decode | stb_image / platform HW | Asset worker thread only |
| Compression | LZ4 (snapshots), zstd (packs) | |
| Hash | xxHash64 | Canonical digest buffer only |
| HTTP | libcurl or platform API | HD fetch worker |
| Test | Catch2 | Headless on desktop |
| Import tools | Python 3.11+ | MTGJSON, CR, optional Forge transpile |

### Tier Map

| Tier | Milestones | Ceiling |
|------|------------|---------|
| 1 Bootstrap | M1–M12 | TCP, God Mode, MQ art, desktop tests |
| 2 Presentation | M13–M16 | HD cache, deck builder, manual lobby |
| 3 Rules Core | M17–M28 | Turn/stack/combat, DSL, subset automation |
| 4 Full Automation | M29–M35 | Layers, Standard-legal 1v1 |
| 5 Multiplayer | M36–M40 | Commander, 2–4 player, mDNS |

---

## 12. Build Roadmap

Flat milestones **M1–M40**. Phases group them. Each phase opens with a **Learning Block**; each milestone includes **what you build** and **acceptance**.

**Estimates:** Phases 1–4 ≈ 4–6 months. Phases 5–8 ≈ 12–24 months. Phases 9–10 ≈ 6+ months.

---

### Phase 1 — Platform Foundation

**Goal:** Shared C++ core compiles on desktop, Android, and iOS; ECS skeleton live.

#### Learning objectives

- CMake toolchains for desktop + mobile
- Generational entity IDs and bump allocators
- POD component arrays and cache locality

#### Milestones

**M1 — CMake multi-target**

```text
core/ empty library
CMake: desktop (Win/Linux/macOS), Android NDK, iOS toolchain
CI: desktop build + unit test runner
```

| Acceptance | All three targets compile; desktop tests pass |

**M2 — Arena allocator + EntityID**

```text
ArenaAllocator: bump allocate, align, reset
EntityId: pack/unpack index + generation; stale detection
```

| Acceptance | 10k alloc/reset cycles; stale ID rejected |

**M3 — ECS component stores + zone index**

```text
ComponentArray<T, MAX_ENTITIES>
ZoneIndex: incremental per-zone sorted lists
```

| Acceptance | Move 100 entities between zones; zone queries O(k) |

**M4 — Mobile shell blank scene**

```text
Android: Kotlin + JNI → init renderer
iOS: Swift + ObjC++ → init renderer
Draw clear color at 60 FPS
```

| Acceptance | 60 FPS blank scene, 5 min stable both platforms |

**M5 — Load cards.mtgpack**

```text
Static arena load binary catalog
Debug UI: scrollable card name list
```

| Acceptance | ≥ 25k names load; lookup by UUID < 1 µs |

---

### Phase 2 — Infrastructure

**Goal:** Config, replay, determinism harness before network and rules.

#### Milestones

**M6 — Config + logging**

```text
load config.yaml → AppConfig
structured log with command index field (when applicable)
```

| Acceptance | All tunables from YAML; log levels work |

**M7 — Match recorder + replay**

```text
MatchRecorder: append commands + keyframes
ReplaySession: drive CommandProcessor from file
```

| Acceptance | Record 100 commands; replay reproduces digest |

**M8 — Determinism harness**

```text
Headless runner: replay log → digest
Cross-build: same log on x86_64 + ARM64 → identical digest
```

| Acceptance | Digest match across platforms on golden log |

---

### Phase 3 — Sandbox MVP (Product Gate M12)

**Goal:** Trusted 1v1 sandbox with P2P sync — **Sandbox product gate**.

#### Milestones

**M9 — Command processor (sandbox opcodes)**

```text
CommandProcessor::apply(ChangeZone | AdjustLife | AdjustCounter)
God Mode validator (always pass)
No floats in synced components
```

| Acceptance | 1000 random applies; digest stable; zero heap alloc in hot path |

**M10 — Primitive card rendering**

```text
Colored rects + card name labels
Optional: MQ texture if asset present
Presentation LayoutComponent (local float OK)
```

| Acceptance | 60 FPS with 30 card entities on screen |

**M11 — TCP lockstep 1v1**

```text
ITransport TCP implementation
LockstepSession + semantic digest verification
Desync halts with error message
```

| Acceptance | Two devices: 100 commands, zero digest mismatches |

**M12 — Full sandbox MVP**

```text
Drag cards (local layout), change zones, adjust life
Undo via replay to prior index
Persist match log to disk
```

| Acceptance | 10 min 1v1 session without crash; undo works; **Sandbox MVP checklist** |

---

### Phase 4 — Presentation

**Goal:** Production-quality card display, deck building, lobby.

**M13 — MQ art pipeline bundled**

| Acceptance | All cards in test deck show MQ art instantly |

**M14 — HD background fetch + LRU + hot-swap**

| Acceptance | HD replaces MQ without stall; cache respects cap |

**M15 — Deck builder UI**

| Acceptance | Build, save, load deck JSON; validate UUIDs exist |

**M16 — LAN lobby (manual IP)**

| Acceptance | Host/join flow; deck hash exchanged in hello |

---

### Phase 5 — Rules Skeleton

**Goal:** Turn structure, stack, priority, combat — no card-specific logic yet.

**M17 — Turn structure FSM**

```text
CR 500–514 states; step events; pass turn command
```

| Acceptance | Full turn cycle in God Mode; step order logged |

**M18 — Stack + priority + auto-yield**

```text
Push/pop stack objects; priority pass; auto-yield when no actions
Host tie-break documented
```

| Acceptance | Two players pass priority; stack resolves in order |

**M19 — Event bus + zone change events**

| Acceptance | Zone change emits event; subscriber count correct |

**M20 — State-based actions (basic)**

```text
704.5f lethal damage, 704.5g zero toughness
```

| Acceptance | Creature with 0 toughness dies; LTB triggers fire |

**M21 — State projector layer 7 only**

| Acceptance | +1/+1 counter and Giant Growth-style effect project correctly |

**M22 — Combat damage pipeline**

| Acceptance | Declare attackers/blockers; damage dealt; first strike deferred flag |

---

### Phase 6 — Card DSL

**Goal:** Data-driven card effects for a Standard subset.

**M23 — DSL schema + compiler**

```text
tools/card_compiler: text DSL → bytecode
Opcode interpreter in core
```

| Acceptance | 10 manual DSL cards execute correctly |

**M24 — Mana payment + casting**

| Acceptance | Cast {2}{R} spell with correct mana deduction |

**M25 — Triggered abilities (ETB, dies)**

| Acceptance | ETB draw effect resolves on stack |

**M26 — Activated abilities**

| Acceptance | Tap land for mana; tap creature for ability |

**M27 — Standard subset ~200 cards**

```text
Optional: forge_transpile for simple scripts
Manual DSL + overrides for gaps
```

| Acceptance | All 200 cards pass compliance scenarios |

**M28 — God Mode toggle off (subset)**

| Acceptance | Illegal cast rejected with CR citation; legal game completable |

---

### Phase 7 — Layer Engine

**M29 — Layers 1–3 (copy, control, text)**

**M30 — Layers 4–5 (type, color)**

**M31 — Layer 6 (ability add/remove)**

**M32 — Layer 7 complete + dependency loops**

| Phase acceptance | Humility + Opalescence interaction correct per CR 613 |

---

### Phase 8 — Automated 1v1 (Product Gate M35)

**Goal:** Standard-legal automated 1v1 — **Automated product gate**.

**M33 — Replacement effects (subset)**

**M34 — Ranked mode prep**

```text
Match digest audit log; format legality checker
Document server-authoritative migration
```

**M35 — Standard-legal automated 1v1**

| Acceptance | Full game without God Mode; target Standard season TBD |

---

### Phase 9 — Multiplayer and Polish

**M36 — Commander zone + 100-card decks**

**M37 — 2–4 player lockstep (stretch)**

**M38 — mDNS discovery + ENet Tier 2**

**M39 — Match history + export**

**M40 — End-to-end product test**

| Acceptance | 30 min Commander casual with friends; no crash |

---

## 13. Performance and Concurrency

Hard constraints: 60 FPS UI; zero heap alloc in command apply; keyframe ≤ 5 ms; layer projection ≤ 2 ms for 50 creatures.

### Threads

| Thread | Role | Priority |
|--------|------|----------|
| `main` | UI input + render | NORMAL |
| `engine` | Command apply, rules, digest | HIGH |
| `network` | Blocking I/O → SPSC queue → engine | HIGH |
| `asset_worker` | HTTP + decode → upload queue | LOW |

**Engine owns all synced state.** No mutex on ECS — single engine thread only. Main thread reads double-buffered `MatchViewSnapshot` published after each command.

### Lock-free SPSC queues

```text
network → [CommandQueue] → engine
asset_worker → [TextureReadyQueue] → main
engine → [ViewSnapshot double-buffer] → main
```

---

## 14. Latency and Bandwidth Budget

| Item | Budget |
|------|--------|
| Command frame size | ≤ 256 B typical; ≤ 4 KB max |
| Commands per turn (with auto-yield) | 5–30 |
| RTT stall UX threshold | Show "waiting" at > 150 ms |
| Snapshot recovery | ≤ 2 MB compressed; ≤ 3 s on Wi-Fi |
| HD preload (120 unique cards @ 8 req/s) | ~15 s background; MQ visible immediately |
| Keyframe snapshot time | ≤ 5 ms |
| Semantic digest compute | ≤ 1 ms |

---

## 15. Testing and Determinism Strategy

| Test type | Purpose |
|-----------|---------|
| Golden replay | Same log → same digest on ARM64 + x86_64 |
| Property tests | Zone moves preserve entity count; no duplicate zone_index |
| Soak test | 1000-command random sandbox without desync |
| Card compliance | Per-card scripted scenarios (T2+ cards) |
| CR citation tests | SBA/combat scenarios link to `rules_index.json` entries |
| Transpiler regression | Forge script in → bytecode out → scenario pass |

**Desktop-first:** run rules tests headless without GPU or network. Mobile CI runs digest golden files only.

---

## 16. Legal and Distribution

- **Fan project** — not affiliated with Wizards of the Coast; no monetization of Wizards IP
- **Attribution** — MTGJSON, Scryfall, Comprehensive Rules source cited in app and docs
- **Scryfall ToS** — respect rate limits; bulk data for art where permitted
- **Distribution** — see [DISTRIBUTION.md](DISTRIBUTION.md) for thumbdrive APK/IPA workflow, iOS sideload notes, and update policy

---

## 17. Glossary, AI Tutor Protocol, and Document History

### Glossary

| Term | Definition |
|------|------------|
| God Mode | Validator disabled; sandbox commands always accepted |
| Synced state | Integer game state replicated via lockstep |
| Presentation state | Local UI-only data excluded from digest |
| Semantic digest | Canonical hash of sorted entity integer fields |
| Macro-command | Single network frame for a complete player action |
| Auto-yield | Engine auto-passes priority when no legal actions |
| Keyframe | Periodic full synced-state snapshot for fast rollback |
| MQ / HD | Medium-quality bundled art / high-quality fetched art |
| DSL | Domain-specific language compiled to effect bytecode |
| CR | Comprehensive Rules — authoritative rules reference text |
| SBA | State-based action (CR §704) |
| APNAP | Active player, nonactive player order for triggers |

### AI Tutor Protocol

When helping on this project:

1. Read user's **Project State** (below)
2. Map to phase + milestone via §12 acceptance criteria
3. Check prerequisites for that phase
4. Give **one next step**, verification command, and pseudocode — not full solution unless asked
5. Prefer replay/determinism harness (M7+) over live device when diagnosing sync bugs

**Project State Template:**

```text
Current milestone: M__
Last passing acceptance test: __
Artefact / branch: __
Blocker: __
```

**Milestone quick index:**

| Range | Phase |
|-------|-------|
| M1–M5 | Platform Foundation |
| M6–M8 | Infrastructure |
| M9–M12 | Sandbox MVP |
| M13–M16 | Presentation |
| M17–M22 | Rules Skeleton |
| M23–M28 | Card DSL |
| M29–M32 | Layer Engine |
| M33–M35 | Automated 1v1 |
| M36–M40 | Multiplayer and Polish |

### Open Questions

| # | Question | Milestone |
|---|----------|-----------|
| 1 | Target Standard format year/set scope? | M27 |
| 2 | bgfx vs raw GLES for iOS/Android parity? | M4 |
| 3 | Host tie-break sufficient for simultaneous pass? | M18 |
| 4 | Ranked anti-cheat: relay server or manual review? | M34 |
| 5 | OTA catalog updates worth complexity vs APK-only? | M40 |
| 6 | Forge transpiler coverage target (% of cards)? | M27 |
| 7 | Academy Ruins API vs direct Wizards CR download? | M6 |

### Document History

| Version | Date | Summary |
|---------|------|---------|
| **1.0** | **June 2026** | Initial consolidated design: hybrid sandbox/automated product modes, C++20 core, semantic sync digest, rules source strategy (CR index + MTGJSON + optional Forge transpile), M1–M40 roadmap, interface contracts |
