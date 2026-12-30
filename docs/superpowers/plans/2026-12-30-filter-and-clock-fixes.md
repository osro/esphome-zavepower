# Filter Schedule and Clock Fixes Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Filter edits change only what the owner changed, and time sync keeps the panel's 12h/24h mode.

**Architecture:** A header-only `FilterEdit` state machine (like `confirmed_commands.h`) holds the changed fields and phase; `balboaspa.cpp` drives it from the clear-to-send and filter-reply boundaries. The clock mode is read from the status message.

**Tech Stack:** C++17, ESPHome 2026.9.0, native assert tests.

**Spec:** `docs/superpowers/specs/2026-12-30-filter-and-clock-fixes-design.md`

## Global Constraints

- No new or renamed entities.
- 30 s deadline per filter edit; no automatic resend of a write.
- Unanswered filter request: retry after 10 s, up to 3 times, then wait for the 5-minute refresh.
- Clock mode is `input_queue[14]` bit 1; it goes into bit 7 of the hour byte.

## Review Focus

- Spa never answers the read: nothing is written, Failed turns on, controls show the spa's values.
- A reply to a request made before the write: not treated as the check.
- A second edit during the check: both edits end up on the spa.
- A short filter reply: ignored, never used as a schedule.
- A time sync before any status message: held, not sent with a guessed mode.

---

### Task 1: Clock mode

**Files:** Modify `components/balboa_spa/balboaspa.{h,cpp}`; create `tests/uart_helpers.h`, `tests/uart_filter_clock_test.cpp`; modify `tests/uart_commands_test.cpp`, `tests/run_native.sh`.

**Produces:** helpers `frame`, `receive`, `status`, `cts` in `tests/uart_helpers.h`; `bool clock_known_`.

- [ ] Move the helpers to `uart_helpers.h`. Test: time set before any status sends no `0x21`; after a status with `body[12] = 0x02` the hour byte is `hour | 0x80`, without it plain `hour`.
- [ ] Run `sh tests/run_native.sh`; expect an assertion failure.
- [ ] In `decodeState` set `spaConfig.clock_mode` and `clock_known_`; remove the read in `decodeSettings`; hold `0x21` until `clock_known_`.
- [ ] Run tests (pass); commit `fix: keep the panel's 12h/24h mode when syncing time`.

### Task 2: Filter refresh

**Files:** Modify `components/balboa_spa/balboaspa.{h,cpp}`, `tests/uart_filter_clock_test.cpp`.

- [ ] Tests: two identical replies both notify and allow the next periodic request; an unanswered request is resent after 10 s, 3 times only; a short reply notifies nothing.
- [ ] Run; expect failure.
- [ ] Drop the CRC-equality skip for `0x23`, require `input_queue[1] >= 13`, add `uint32_t filter_requested_at_` and `uint8_t filter_retries_`.
- [ ] Run (pass); commit `fix: keep refreshing the filter schedule`.

### Task 3: Read, change, write, check

**Files:** Create `components/balboa_spa/filter_edit.h`; modify `balboaspa.{h,cpp}`, `switch/filter2_switch.cpp`, `tests/uart_filter_clock_test.cpp`.

**Produces:** `class FilterEdit` with `enum Phase { IDLE, READING, WRITING, VERIFYING }`; `enum Field { F1_START, F1_DURATION, F2_START, F2_DURATION, F2_ENABLE }`; `void set(Field, uint8_t a, uint8_t b, uint32_t now)`; `void clear()`; `bool expired(uint32_t now) const`; `bool apply(SpaFilterSettings &) const` (false = enable refused); `bool matches(const SpaFilterSettings &) const`. Also `void BalboaSpa::enable_filter2()`.

Rules: any `set` moves to READING, restarts the deadline and keeps unconfirmed fields. Only a reply to a request sent in the current phase advances it. `matches` ignores Filter 2 times when it is disabled. `request_filter_settings_update()` does nothing while an edit is active. `commands_pending()` includes the edit.

- [ ] Tests: one-field edit after boot; panel change preserved; several edits, one write; temperature command plus edit both sent; Filter 2 off/on keeps times; on with 00:00 duration refused; mismatch and silence set `command_failed()`; earlier reply after the write ignored; edit during the check keeps both.
- [ ] Run; expect failure.
- [ ] Implement; remove the `target_filter*` members; Filter 2 switch calls `enable_filter2()` / `disable_filter2()` and publishes the requested state.
- [ ] Run (pass); commit `fix: change only the edited filter settings`.

### Task 4: Docs and firmware build

**Files:** Modify `README.md`, `components/balboa_spa/UPSTREAM.md`.

- [ ] Describe the filter edit behaviour, the clock fix and the one-time 24h reset on the panel.
- [ ] Run `.venv/bin/python tests/check_firmware.py --compile`; expect success.
- [ ] Commit `docs: describe filter edits and clock mode`.
