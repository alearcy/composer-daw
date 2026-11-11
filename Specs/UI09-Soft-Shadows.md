# UI09 — Soft shadows with melatonin_blur

## Scope

Give the interface a little physical depth with soft, cached shadows drawn by
[melatonin_blur](https://github.com/sudara/melatonin_blur), without turning the calm flat style into
cards. Shadows are subtle: short, dark and low-opacity, felt rather than noticed.

In scope:

- Dependency: `melatonin_blur` as a pinned local checkout in `.dependencies/melatonin_blur`, added as a
  JUCE module after JUCE; the build downloads nothing. It links into `Composer::Style` only.
- `Composer::Style::paintLiftShadow(g, path)`: the shadow of something the composer is holding.
- `Composer::Style::paintRegionShadow(g, casting, direction)`: the short shadow a chrome region casts
  into the gap next to it.
- `LookAndFeel::drawLinearSlider`: the fader cap's hard offset shadow becomes a soft drop shadow, always on.
- `LookAndFeel::drawRotarySlider`: knobs get the same always-on shadow; the knob leaves room below
  itself so its own bounds never cut the shadow.
- `paintWidthKnob`: the channel strip's stereo width knob shares the knob body and shadow, and shows
  its value as a fan of sound instead of a pointer (one ray at mono, 60 degrees each side at 100%),
  easing to a new value.
- `paintKeybed`: black keys cast one faint shadow onto the white deck, for a touch of realism without
  skeuomorphic bevels or gradients.
- `PianoRoll`: notes being moved (or copied) by a drag are lifted.
- `Arrangement`: parts being moved (or copied), alone or as a group, are lifted.
- `paintChannelBackground`: no coloured edge or stripe; a custom track colour washes the whole strip at
  the track header's 10%, and role accents become the same wash.
- `MainComponent`: the transport bar casts a shadow down into the gap above the sequencer. The channel
  strip casts none.

Out of scope: menus, popups, tooltips, dialogs, resize and draw gestures, background blur, text
shadows, and any shadow used as a section rule.

## Invariants

- The kit owns the picture: the host passes a path, a region or a slider state; shadow colours,
  radii and offsets live in the kit only.
- A lifted object paints above the objects it is not part of, and the shadow paints under it.
- Lift begins when a move or copy drag has actually displaced the object, not on press, so a plain
  click never flashes a shadow. Resize, draw, paint, erase and marquee never lift.
- Region shadows never draw a line: they are a soft falloff inside the existing margin.
- Shadows are cached: equal shapes at different positions reuse one blurred image, so scrolling,
  zooming, playback and drags never recompute a blur per frame. Only a new shape re-blurs.
- Shadows are display only: no model, selection, history or command change.

## Acceptance

- Automatic: style tests render a lift shadow and a region shadow into an image and find
  non-transparent, dark pixels outside the shape and none on the far side of a region shadow.
- Automatic: existing style, session and transport tests pass; the app builds.
- GUI: drag notes and parts and see them lift; faders and knobs show their shadow at rest;
  the transport shows a soft edge into its margin, the pan knob shadow is not cut, black keys
  have a faint shadow; scrolling and playback stay smooth.
