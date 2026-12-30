# Filter schedule and clock fixes: design

Status: awaiting approval. Release 1 of 3 (see "Later releases").

## Why

The project is for everyone who owns this board. Today two ordinary dashboard
actions can change spa settings the owner did not touch:

- **Editing one filter value can overwrite the others.** The filter command
  always carries the whole schedule, built from `target_filter*` fields that
  start at zero and are never filled from the spa. After a reboot, changing
  Filter 1's start time sends a 00:00 duration and disables Filter 2.
- **Sync Spa Time switches the panel to a 12-hour clock.** The hour byte's
  bit 7 selects 24h display and we never set it. The time-sync blueprint
  presses this button on every run.

A related defect: **a lost filter reply stops the refresh for good.** The
request stays marked outstanding, so later changes made on the topside panel are
never seen. (An identical reply is also skipped if no status message arrived in
between, which is rare in practice.)

Implementation also found that **status messages overwrite a time waiting to be
sent**, so a sync can write the spa's old time back.

These come from reading the code; tests must reproduce each before it is fixed.

## Goals

- Changing one filter value changes only that value on the spa.
- Syncing the time keeps the panel's current 12h/24h display.
- Schedule changes made on the panel appear in Home Assistant within about
  5 minutes.

## Non-goals

- Merging upstream v2.37, a general command queue, or retries for temperature,
  blower and light 2 (release 2).
- New entities or renamed entities. Existing dashboards and automations keep
  working unchanged.

## Behaviour

**Filter edits: read, change, write, check.**

1. An edit records only the fields the owner changed and asks the spa for its
   current schedule. Further edits made before the write join the same change.
2. When the schedule arrives, the changed fields are applied to it and the
   whole result is sent at the next transmission slot. This uses its own
   pending flag, so a temperature or clock command cannot replace it.
3. The schedule is read again. If it matches, the edit is done. If not, the
   controls return to what the spa reports.
4. Spa Command Pending is on from edit to check. If the check does not match, or
   30 seconds pass after writing, steps 1 to 3 run once more. Spa Command Failed
   turns on if that also fails, or if 30 seconds pass with nothing written.
   (The single resend was added after a trial on a spa, where one of five writes
   was not applied.)

The reply in step 2 is not published, so controls don't flicker back to the old
value. An edit made after the write starts a new cycle.

Filter 2 rules:

- Setting its start or duration still enables it, as documented today.
- Turning it off sends its stored start and duration with only the enable bit
  cleared, so turning it on again restores them. Today the start hour is lost.
- Turning it on is still refused when its duration is 00:00, now judged from
  the freshly read schedule.

**Filter refresh.** Every valid filter reply is processed, identical or not. An
unanswered request is retried after 10 seconds, up to 3 times, then left until
the next 5-minute refresh.

**Clock.** The 12h/24h mode is read from the status message (`input_queue[14]`
bit 1) and copied into bit 7 of the hour when setting the time. A time command
waits until a status message has been received. The current code, and upstream's
fix, read the mode from `input_queue[3]`, which is the constant message-type
byte `0xBF`, so they always see 24h. The byte position comes from the
independent `balboa_worldwide_app` implementation.

A panel that an earlier sync already switched to 12h must be set back to 24h
once on the panel. The release notes say so.

## Approaches

For the overall reliability work the owner chose **A**:

- **A. Merge upstream v2.37 into our copy, keeping confirmed commands (chosen).**
  One larger merge, but it brings upstream's wider testing and makes later
  updates easier.
- **B. Copy selected fixes onto v2.30.** Smaller now, drifts further over time.
- **C. Return to using upstream directly.** Least upkeep, but loses confirmed
  commands unless upstream accepts them.

These fixes ship first, on the current version, because they affect owners now.

For the filter fix itself (builder's calls):

- **Read before each write (chosen).** Correct after a reboot and after changes
  on the panel, at the cost of a short delay.
- **Fill the targets from the last read.** Simpler, but can undo a change made
  on the panel since that read.
- **Refuse edits until a schedule is read.** Automations running just after a
  reboot would silently do nothing.

## Testing

Native tests in `tests/uart_commands_test.cpp`, each failing first:

- one-field edit after boot preserves the other values
- edit after a change made on the panel preserves that change
- several quick edits become one correct write
- a temperature command alongside a filter edit: both are sent
- Filter 2 off then on keeps its times; on with 00:00 duration is refused
- identical replies keep refreshing; a lost reply is retried
- mismatch and timeout turn on Spa Command Failed
- time sync keeps 12h and 24h, and waits for a first status

Then the full firmware build, and a trial on the owner's Luosto S before
release: edit one filter value after a reboot, turn Filter 2 off and on, change
the schedule on the panel, and sync the time. Whether the spa keeps Filter 2's
times while disabled is only known after this trial.

## Release

A `fix:` release, expected to be 1.1.3. The open 1.2.0 release PR lists only old
changes and must not be merged as it is. After this work reaches `main`, check
that release-please has rebuilt it with only these fixes; correct it if not.
Offer the filter and clock fixes upstream.

## Later releases

2. Merge v2.37; queue and confirm temperature and other remaining commands.
   Upstream's automatic °C/°F detection reads the same constant byte, so it
   needs the same correction.
3. Easier for other owners: automatic °C/°F, extra-pump options, a spa-model
   report template, and a cheapest-hours filter blueprint.
