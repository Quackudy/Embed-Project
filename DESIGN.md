---
name: Night light
description: A local working page for reported board state and light control.
colors:
  ink: "#172d41"
  muted: "#496275"
  blue: "#174f77"
  ground: "#edf4f8"
  paper: "#fff"
  line: "#bccfdb"
  error: "#a52332"
  focus: "#854d00"
  setup: "#dfeaf2"
  input-line: "#7893a6"
  blue-hover: "#103c5b"
  disabled-ink: "#5b6b77"
  disabled-ground: "#eef1f4"
typography:
  display:
    fontFamily: "system-ui, sans-serif"
    fontSize: "1.875rem"
    fontWeight: 700
    lineHeight: 1.2
    letterSpacing: "-.025em"
  title:
    fontFamily: "system-ui, sans-serif"
    fontSize: "1.125rem"
    fontWeight: 700
    lineHeight: 1.4
  body:
    fontFamily: "system-ui, sans-serif"
    fontSize: "16px"
    lineHeight: 1.5
  label:
    fontFamily: "system-ui, sans-serif"
    fontSize: ".875rem"
    fontWeight: 600
rounded:
  control: "6px"
  meter: "4px"
spacing:
  small: "8px"
  button-gap: "12px"
  medium: "16px"
  large: "24px"
  section: "32px"
  workspace: "40px"
components:
  button-primary:
    backgroundColor: "{colors.blue}"
    textColor: "{colors.paper}"
    rounded: "{rounded.control}"
    padding: "10px 20px"
  button-secondary:
    backgroundColor: "{colors.paper}"
    textColor: "{colors.blue}"
    rounded: "{rounded.control}"
    padding: "10px 20px"
  input:
    backgroundColor: "{colors.paper}"
    textColor: "{colors.ink}"
    rounded: "{rounded.control}"
    padding: "10px 12px"
---

# Design System: Night light

## Overview

A compact working page in the selected civic-wayfinding direction: a blue header, pale-blue connection area, and white control surface. System typography and plain labels keep attention on reported board state.

## Colors

Blue identifies actions and the selected mode. Ink and muted text separate readings from explanation. Pale setup and ground tones organize the page; red identifies errors and brown marks keyboard focus.

## Typography

System sans-serif throughout. Display is the page heading; title is the section heading. Readings use 1.125rem semibold text and tabular numerals. Body is 16px; hints, labels, and freshness use .875rem.

## Layout

The main surface is at most 1120px wide, with a 304px connection column and a flexible workspace. Workspace padding is 32px 40px; the setup area uses 32px. Section dividers have 32px spacing. Readings form a two-column grid, and paired actions share a row.

At 1152px and below, the main surface has 24px outer margins. At 760px and below it becomes one column with 16px outer margins and 24px panel padding. Setup comes first while disconnected; after NETPIE connects, the workspace moves above setup. The readings grid remains two columns.

## Elevation & Depth

Flat tonal regions and thin dividers provide structure. No shadows, gradients, or decorative imagery.

## Shapes

Panels have square corners. Inputs and buttons use 6px corners and at least 44px height; the WebKit meter track uses 4px corners. Keyboard focus uses a 3px outline with 4px offset.

## Components

Connect and the reported selected mode use filled blue buttons. Other actions use outlined buttons. Hover darkens filled buttons and tints outlined buttons; disabled controls have muted styling. Inputs retain visible labels; token and secret fields are masked. The relative room-light meter is hidden until a sensor reading exists.

State selection follows telemetry. Commands show a waiting message until both acknowledgment and matching reported state arrive. Controls require a report less than five seconds old; manual power and the brightness slider also require Manual mode. The slider sends on release and distinguishes its requested percentage from the reported board setting. Older firmware leaves unsupported controls unavailable. RGB remains selectable in Auto and Manual using a canvas spectrum plus keyboard-accessible native Red/Green sliders and a computed Blue output. Draft ratios and the approximate preview remain separate from Board mix telemetry. Stale readings remain visible and explicitly labeled.

## Do's and Don'ts

- Do show connection freshness and board-confirmed state.
- Do keep form entries out of browser storage; user-approved saved credentials live in ignored local config.json.
- Don't enable controls without fresh telemetry.
- Don't add fabricated readings or decorative assets.
