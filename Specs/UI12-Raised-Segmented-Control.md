# UI12 — Raised segmented control

Status: done. Implemented in the kit; confirmed by the composer (2026-12-02); merged in #21 with CI green on main. History: [Evidence/UI12-Raised-Segmented-Control.md](../Evidence/UI12-Raised-Segmented-Control.md).

Mockup: [Clef UI12](https://claude.ai/artifact/576ZYUB13jx4ckNey7gM1L), approved.

## Behaviour

`style::SegmentedControl` (two to four exclusive choices) no longer draws a recessed well. Each choice is a raised
[text button](../UI/Library/components/text-button.md) of the same body height as every raised control, laid side by side
with equal widths and `SegmentedControl::segmentGap` (4 px) between them. The chosen one is `peacock` with no top light;
the others are `field` with a `text` label. Hover adds the `controlEdge` edge, keyboard focus the `accent` edge, and a
disabled segment is flat `panel` with a `divider` edge. Behaviour is unchanged: a click is `onSelect`, the host reports
the value back with `setSelected`, segments stay real `TextButton`s.

Every host keeps its bounds and its commands: Browser, Settings (Startup, automation mode, plugin format), the startup
chooser, the chord write dialog, the plugin picker, the new-track type and the assistant provider.

## Acceptance

- Kit test: segments are raised `field` buttons separated by the gap, with no well; the lit one is `peacock`.
- Library: [segmented control](../UI/Library/components/segmented-control.md) and [foundations](../UI/Library/foundations.md) describe the raised control; snapshots re-rendered.
- Manual: each host surface above shows the control raised; no label is clipped at the narrowest width.
- CI green on the pull request.
