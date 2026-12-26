---
name: ChemLab
description: Neutral dark panels over a bright 3D chemistry lab, with one blue accent
colors: {
  accent: "#6fb8f2", accent-hover: "#93caf5", accent-pressed: "#5e9cce", on-accent: "#10161b", selected: "#284c68",
  ground: "#1a1d20", panel: "#23272b", raised: "#343a40", hover: "#434b53",
  line: "#3c434a", edge: "#76818c", text: "#f2f4f5", soft: "#b6bec6", plate: "#1a1d20e6",
  error: "#ff9d8c", hazard: "#c5281c", light: "#ffffff", ink: "#1a1d20", cap: "#17497a"}
typography:
  display: {fontFamily: "Source Sans 3", fontSize: "54px", fontWeight: 600}
  title: {fontFamily: "Source Sans 3", fontSize: "32px", fontWeight: 600}
  banner-title: {fontFamily: "Source Sans 3", fontSize: "28px", fontWeight: 600}
  section: {fontFamily: "Source Sans 3", fontSize: "25px", fontWeight: 600}
  plate-number: {fontFamily: "Source Sans 3", fontSize: "24px", fontWeight: 600}
  heading: {fontFamily: "Source Sans 3", fontSize: "20px", fontWeight: 600}
  primary: {fontFamily: "Source Sans 3", fontSize: "19px", fontWeight: 600}
  menu: {fontFamily: "Source Sans 3", fontSize: "19px", fontWeight: 400}
  strong: {fontFamily: "Source Sans 3", fontSize: "18px", fontWeight: 600}
  body: {fontFamily: "Source Sans 3", fontSize: "18px", fontWeight: 400}
  plate: {fontFamily: "Source Sans 3", fontSize: "17px", fontWeight: 400}
  small: {fontFamily: "Source Sans 3", fontSize: "16px", fontWeight: 400}
rounded: {sm: "2px", md: "4px", lg: "6px"}
spacing: {tight: "4px", base: "8px", buttons: "12px", hud-margin: "14px", band: "18px", menu-margin: "34px", columns: "56px"}
components:
  button: {backgroundColor: "{colors.raised}", textColor: "{colors.text}", typography: "{typography.body}", rounded: "{rounded.md}", padding: "9px 18px"}
  button-hover: {backgroundColor: "{colors.hover}"}
  button-pressed: {backgroundColor: "{colors.accent}", textColor: "{colors.on-accent}"}
  button-disabled: {backgroundColor: "{colors.panel}", textColor: "{colors.soft}"}
  button-primary: {backgroundColor: "{colors.accent}", textColor: "{colors.on-accent}", typography: "{typography.primary}", rounded: "{rounded.md}", padding: "10px 22px"}
  button-primary-hover: {backgroundColor: "{colors.accent-hover}"}
  button-primary-pressed: {backgroundColor: "{colors.accent-pressed}"}
  button-compact: {backgroundColor: "{colors.raised}", textColor: "{colors.text}", typography: "{typography.small}", rounded: "{rounded.md}", padding: "3px 10px"}
  list-entry: {textColor: "{colors.text}", rounded: "{rounded.md}"}
  list-entry-hover: {backgroundColor: "{colors.raised}"}
  list-entry-selected: {backgroundColor: "{colors.selected}"}
  field: {backgroundColor: "{colors.ground}", textColor: "{colors.text}", rounded: "{rounded.md}", padding: "5px 10px"}
  sheet: {backgroundColor: "{colors.panel}", rounded: "{rounded.lg}", padding: "18px 20px"}
  card: {backgroundColor: "{colors.panel}", rounded: "{rounded.lg}", padding: "26px 30px", width: "520px"}
  plate: {backgroundColor: "{colors.plate}", textColor: "{colors.text}", rounded: "{rounded.lg}", padding: "11px 14px"}
  inset: {backgroundColor: "{colors.raised}", rounded: "{rounded.md}", padding: "9px 12px"}
  bottle-label: {backgroundColor: "{colors.light}", textColor: "{colors.ink}", rounded: "{rounded.sm}", padding: "14px"}
  hazard-banner: {backgroundColor: "{colors.hazard}", textColor: "{colors.light}", padding: "14px 24px"}
---

# Design System: ChemLab
`docs/DESIGN.md` is the product specification; this file is only about the look.

## Overview
**Creative North Star: "The Game Menu Around a Real Lab"**

A standard game menu: neutral dark panels over the lab with one accent colour. The panels step back, so that the bright room, the glass and the student's numbers are what is seen. The look is plain and calm. Only the loading screen moves, to show that it is at work.

The source is `game/screens/lab_ui.gd` (class `LabUi`): colours, sizes and one Theme for all screens. If this file and the code differ, the code is right. The report that the program exports as HTML has its own style in `core/src/report_html.cpp` and is not part of this system.

**Key Characteristics:**
- Dark, slightly cool grey fills; one light blue accent; red kept for danger and errors.
- One typeface in two weights.
- Flat: no shadows, gradients or blur.
- Signs, keys and hazard pictures are drawn by code.

## Colors
Neutral greys carry the interface. The names below are the constants in `LabUi`, in lower case.
### Primary
- **Bottle-cap Blue** (`accent`): the main action, the current step, the chosen option, the speed of time, the filled part of sliders and progress bars, the caret and selected text. It is the blue of the bottle caps in the lab, made lighter for a dark ground. Words on it use `on-accent`.
- **Deep Selection Blue** (`selected`): the chosen entry of a list, with the usual light text.
### Secondary
- **Hazard Red** (`hazard`): the Hazard banner, the frame around the window while a Hazard is active, and the border of the hazard signs on Reagents.
- **Error Salmon** (`error`): the words of an error on a dark panel.
### Neutral
- **Ground** (`ground`): title and button bands, inside of fields. **Panel** (`panel`): the content of a screen. **Raised** (`raised`): what can be pressed. **Hover** (`hover`): pointed at; also slider tracks and scroll bars.
- **Line** (`line`): rules between table rows. **Edge** (`edge`): around fields and the question card.
- **Text** (`text`): words, and the focus ring. **Soft** (`soft`): explanations, units, placeholders, disabled buttons.
- **Plate** (`plate`): `ground` at 90 %, for everything that floats over the lab.
- **Light**, **Ink** and **Cap** (`light`, `ink`, `cap`): bottle labels, and the buttons on the banner.

The ten category colours of the periodic table are data colours. They live in `ElementGrid.CATEGORIES` and are used only there and on the tile of an Element. None is red, and each has a letter from A to J.
### Named Rules
**The Red Rule.** Red is for Hazards and errors only. No category, button or decoration may be red.

**The One Accent Rule.** Blue marks the main action, the current place or the choice. There is no second accent.

**The Not By Colour Alone Rule.** Every colour that means something comes with a word, a letter or a sign.

## Typography
**Font:** Source Sans 3, Regular (400) and Semibold (600). A sign that it lacks comes from the engine's own font.

It is the only downloaded asset that is allowed. Its files in `game/screens/fonts/` must stay unmodified, because the font name is reserved.

Sizes are layout units at text size 1.0. The student can choose 1.0, 1.15 or 1.3. Hierarchy comes from size, weight and `text` against `soft`.
### Hierarchy
- **Display** (600, 54): the name on the main menu. The symbol on an Element's page (92) and the points of a grade (60) override its size.
- **Title** (600, 32): the title of a screen. **Section** (600, 25): a large part of it, or a question.
- **Heading** (600, 20): a group, or the current step. **Strong** (600, 18): names and values.
- **Body** (400, 18): running text. **Soft** has the same size in the soft colour.
- **Small** (400, 16): column heads, times and side remarks. **Accent** and **Error** (600, 17): a short line in that colour.
- **Plate** (400, 17), **PlateStrong** (600, 18), **PlateSoft** (400, 16), **PlateNumber** (600, 24): on the plates of the HUD.
- **BannerTitle** (600, 28) and **BannerText** (400, 20): on the Hazard banner.
- **InkTitle** (600, 30), **InkHeading** (600, 20), **InkStrong** (600, 18), **Ink** (400, 18): on something light.

Drawn text is smaller in two places: names on keys (15) and the small figures of the periodic table (at most 14, less in a low cell).

## Layout
All measures are Godot layout units. The design size is 1366 × 768. The window scales everything by the smaller of width / 1366 and height / 768, between 0.6 and 6. Windows from 1024 × 768 to 1920 × 1080 are supported.

- **Sheet screens** (`sheet()`): a dark band with the title, the content on `panel`, and a dark band with the buttons. The bands reach across the window. Side margins are 5.5 % of the width, or more, so that the content is at most 1320 wide. Columns are 56 apart; the catalog uses 28 and the Lab Notebook 44. The main action usually stands first in the lower band.
- **Menu screens** (`menu()`): the picture of the bench fills the window. A full-height column stands on the left (372 wide, growing at half the rate of the text). One Sheet stands on the right, 34 from the edges and as high as its content: 500 wide on the main menu, 860 on the pause menu.
- **HUD**: plates keep to the edges, 14 from the window. Steps are top left (330 wide), status top right, the thing in view with its keys bottom left, and messages top centre, at most three. The middle belongs to the work. The Hazard banner pushes the plates down and never covers them; under it only the newest message shows.
- **Long content** (`scrolling()`): each column scrolls by itself, only up and down. It leaves 4 units around its content so that the focus ring is not cut off.

Common gaps are 4, 8 and 12. Widths that hold text grow with the text size.

## Elevation & Depth
There are no shadows. Depth is a step in grey: `ground`, `panel`, `raised`, `hover`. Panels on a menu are 97 % opaque and plates 90 %. A question darkens the screen behind it with black at 60 %, and its Card has a thin `edge` line.

**The Fill First Rule.** A fill separates one area from the next. Lines are for table rows, fields, disabled buttons, the question card and tooltips.

## Shapes
Corners are slightly rounded: 6 for floating panels, 4 for buttons, fields and insets, 2 for bottle labels and thin bars. Bands, the menu column and the Hazard banner are square. The hazard sign is a red-edged white diamond, and no other element has this shape.

## Components
### Buttons
- **Primary:** blue with dark Semibold words. In a question the safe answer ("No, go back") is Primary and has the focus.
- **Button:** grey fill, for all other actions. **Compact:** the small form inside content.
- **Choice of one:** a row of Buttons or Compacts; the chosen one is blue with dark words.
- **Disabled:** `panel` fill, a thin `line` border and soft words.
- States change at once, without a transition.
### Lists
- **Menu** (main and pause menu), **Side** (groups, pages) and **Row** (catalog, experiments) are plain words until pointed at (`raised`) or chosen (`selected`). In a Menu the fill reaches 12 past the words, so that the words stay in line with the title.
### Focus
- A ring in `text`, 2 wide. It stands 4 outside a Button or slider, and inside the edge of fields and list entries. In the periodic table it is 3 wide around the current Element.
### Fields
- `ground` fill with a thin `edge` line and a soft placeholder. The caret is blue. The error stands in words beside the heading.
### Panels
- **Sheet** on menus, **Card** for a question, **Plate** over the lab, **Inset** for a hint inside a plate.
- **Bottle label:** white with a 4-unit `cap` line above and below, as on the bottles in the lab.
### Signs and keys
- `LabGlyph` draws `check`, `empty`, `current`, `warning`, `arrow` and `minus`. `LabKey` draws a key (22 high) or a mouse with the button in question filled. `HazardSign` draws the six hazard pictures, with the word beside them or as the accessible name.
### Hazard banner
- A red band across the top, a 64-unit warning triangle, the title "Hazard: ...", and all five responses as white boxes with their number keys. An 8-unit red frame runs around the window. While a response is under way, or if the Hazard is severe, the responses are hidden.
### Picture of the bench
- `game/screens/pictures/bench.webp` stands behind the menus and the loading screen. It is a photograph of the project's own 3D lab, made by `game/screens/tests/take_menu_picture.gd` on 2026-12-26. It contains no generated or downloaded imagery. Make it again with that script when the room or the Apparatus change.

## Do's and Don'ts
### Do:
- **Do** take colours, sizes and builders from `LabUi`, and build a new screen with `sheet()` or `menu()`.
- **Do** keep text contrast at 4.5:1 or more, also for a plate over a white wall.
- **Do** make everything work by keyboard, with a focus that is always visible.
- **Do** run `game/screens/tests/show_screens.gd` at several window and text sizes after a change to the look, and look at its pictures.
### Don't:
- **Don't** use red for anything but Hazards and errors.
- **Don't** cover the middle of the view while the student works.
- **Don't** add blur or moving decoration. The program has to run well on an old laptop.
- **Don't** add downloaded pictures, icons or a second typeface, and don't change the font files.
