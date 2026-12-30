# Estimated water temperature: design

Status: approved in conversation 2026-12-30.

## Why

The spa only measures the tub while water is flowing. In Rest mode the shown
temperature can be many hours old. Nine idle periods on one spa cooled at a
steady 0.2 C/h or so, and a fixed median rate predicted the next reading within
0.3 C in seven of them.

## What owners get

- **Estimated Water Temperature**: the real reading while water flows, and the
  last one minus the learned cooling while idle.
- **Cooling Rate** (diagnostic), in C/h.
- Water Temperature is unchanged. Each device learns only from its own spa;
  nothing is shared and there is nothing to configure.

## Rules

- A reading counts once a pump has run for 5 minutes, so that cold pipe water
  has cleared.
- An idle period of 4 to 48 hours gives one rate: the drop from the last reading
  to the first settled one, over the idle time. Rises, and rates above 1.5 C/h,
  are ignored. The median of the last seven is used.
- An idle period that includes a restart or a lost connection is not learned
  from, because a pump may have run unseen. The estimate itself continues.
- While idle the estimate is unknown until one period has been learned, and
  after 48 hours without a reading.
- The last reading and the rates are kept in flash, written when a run settles,
  ends, once an hour during a run, and when a rate is learned.

## Approaches

- **In the firmware (chosen):** every owner gets it with an update. Adapts to a
  cold snap over several periods rather than at once.
- **In Home Assistant:** can use an outdoor sensor easily, but each owner must
  install and configure it.
- **One rate shared by all spas:** rejected; insulation and climate differ.

## Open

What the spa sends while idle is not fully understood: it has been seen sending
both no reading and a steady one. Until a trial with the raw value recorded
explains this, readings with no pump running are not used.
