---
id: ui
title: User interface
order: 12
description: UI entities, how they are laid out, and what games can do with them today.
---

# User interface

UI entities live in a [[entities::UICanvas]], which draws them over the game: the camera does not move them.

::: warning Limits
The UI system is used by the editor and is not finished for games:

- Scripts cannot read or change UI entities, or know that a button was pressed.
- Most layout options cannot be changed in the inspector, and some are not stored in scene files.

:::

## Show a label {#first-label}

1. In the scene editor, add a `UIRect` to the scene. The editor puts it in a new `UICanvas`.
2. Add a `UILabel` inside the `UIRect`, select it and write its `text`.
3. The label shows in the scene view, in the frame of the game window. Pan and zoom move it with the rest of the view;
   in the game, it stays on the screen whatever the camera does.

## Canvas {#canvas}

A `UICanvas` is the root of a UI: it lays out the UI entities that are its children and draws them over the world. A UI
entity is drawn only if its first ancestor that is not UI is a canvas: a UI entity directly in the scene, or under a
`Sprite2d`, is not drawn.

When you add a UI entity in the scene editor to an entity that is neither UI nor a canvas, the editor creates a canvas
there and puts the new entity in it.

| Field          | Default | Description                                                                                                |
| -------------- | ------- | ---------------------------------------------------------------------------------------------------------- |
| `layer`        | 1       | Draw order: a higher layer is drawn over a lower one, and gets the mouse first. Below 0, under the world.  |
| `visible`      | Yes     | Hides the canvas and all its UI.                                                                           |
| `match_window` | No      | Lays out at the size of the window, instead of the size set in the [[project-settings\|project settings]]. |

The canvas is laid out at the window size of the project settings, then scaled to the window with the same
[[screen-sizes|stretch mode]] as the world. With the `disabled` stretch mode, or `match_window`, it is laid out at the
real size of the window.

Several canvases can be in a scene, for a HUD and a pause menu for example. The mouse goes to the highest layer that
has a UI entity under it; the canvases under it do not see it. A canvas that fills the screen with a container takes
the mouse everywhere, even where the container draws nothing.

The scene editor shows the canvases but does not send them the mouse: buttons and fields do not react in the scene view.

## UI entities {#types}

| Type                             | Draws                                   |
| -------------------------------- | --------------------------------------- |
| [[entities::UI]]                 | Nothing: groups and places its children |
| [[entities::UIRect]]             | A rectangle with a border and corners   |
| [[entities::UILabel]]            | Text                                    |
| [[entities::UIImage]]            | An image                                |
| [[entities::UIButton]]           | A `UIRect` that reacts to the mouse     |
| [[entities::UIInput]]            | A text field                            |
| [[entities::UITextInput]]        | A text field for a string               |
| [[entities::UINumberInput]]      | A text field for a number               |
| [[entities::UICheckBox]]         | A checkbox                              |
| [[entities::UISlider]]           | A slider                                |
| [[entities::UiDropdownMenu]]     | A menu that opens under the mouse       |
| [[entities::UIFoldableTreeItem]] | A [row that folds its children](#tree)  |

The other UI types in the list belong to the editor.

`UICheckBox`, `UISlider`, `UiDropdownMenu` and `UIFoldableTreeItem` create their parts as children when they are
created. These are ordinary entities: they show in the scene tree, and you edit, rename or delete them like any other
entity. They are saved with the scene. To change the color of a slider's handle, select the handle and change its
`UIRect`.

| Widget               | Its children, in order                                                                              |
| -------------------- | --------------------------------------------------------------------------------------------------- |
| `UICheckBox`         | The box (`UIImage`), which holds the tick (`UIImage`, shown while the box is checked)               |
| `UISlider`           | The handle (`UIRect`)                                                                               |
| `UiDropdownMenu`     | The label (`UILabel`), then the menu that opens (`UIRect`): put the items in the menu               |
| `UIFoldableTreeItem` | The row (the chevron button, the title button, then the trailing area), then the children container |

A widget finds its parts by their place among its children, not by their name. Keep them first, in this order: an
entity you add to the widget itself goes after them.

When the scene is loaded, the widget creates its parts again and the saved children fill them, by type and in order, so
each part is there once, with what you changed on it. A part you deleted is created again with its default values when
the scene is next loaded. Until then the widget works without it: a dropdown without its label or its menu is drawn as a
plain button.

The state of a widget is in its own component: `checked` on `CheckBox`, `value`, `min` and `max` on `UISlider`, `group`
on `Dropdown`, `open` on `FoldableTreeItem`.

## UI {#ui-component}

Every UI entity has this component:

| Field      | Default | Description                                                         |
| ---------- | ------- | ------------------------------------------------------------------- |
| `visible`  | Yes     | Hides the entity and its children.                                  |
| `modulate` | White   | Tint. For a label, the color of the text: a new label starts black. |

## Layout {#layout}

`Layout` sets the size of an entity and the place of its children, which are in a row. The inspector shows its fields but
cannot change them. Write them in the scene file:

```json
"Layout": {
    "width": { "type": 2, "size": { "min": 200, "max": 200 } },
    "height": { "type": 0, "size": { "min": 0, "max": 0 } },
    "padding": { "left": 8, "right": 8, "top": 8, "bottom": 8 },
    "gap": 4,
    "floating": { "enabled": false, "offset": { "x": 0, "y": 0 } }
}
```

| Field      | Description                                                                                         |
| ---------- | --------------------------------------------------------------------------------------------------- |
| `width`    | [Size](#sizes) on the horizontal axis                                                               |
| `height`   | [Size](#sizes) on the vertical axis                                                                 |
| `padding`  | Space between the edges and the children, in pixels                                                 |
| `gap`      | Space between two children, in pixels                                                               |
| `floating` | When `enabled`, places the entity at `offset` from the top-left corner of the window, over the rest |

### Sizes {#sizes}

| `type` | Name    | Size of the entity           | `size`                               |
| ------ | ------- | ---------------------------- | ------------------------------------ |
| 0      | Fit     | That of its contents         | `min` and `max`, where 0 is no limit |
| 1      | Grow    | The space left by the others | `min` and `max`, where 0 is no limit |
| 2      | Fixed   | `min` pixels                 | The same `min` and `max`             |
| 3      | Percent | A part of its parent         | A number from 0 to 1                 |

The direction (horizontal), the alignment of the children, the aspect ratio, the scrolling and the depth order are not
stored in scene files.

### Scrolling {#scrolling}

An entity whose contents do not fit scrolls when the mouse wheel or the trackpad is used over it, if scrolling is enabled
on that axis (`clip` in C++). The innermost entity under the mouse that can still move takes the scroll; once it reaches
the end, its parents do not move. Shift and the wheel scroll horizontally. A mouse wheel moves 40 pixels per notch and
glides there; a trackpad follows the fingers. Pressing and dragging does not scroll.

## Rect {#rect}

| Field           | Default  | Description                                                                               |
| --------------- | -------- | ----------------------------------------------------------------------------------------- |
| `color`         | White    | Color of the rectangle                                                                    |
| `corner_radius` | 0        | `top_left`, `top_right`, `bottom_left`, `bottom_right`. In the scene file only.           |
| `border`        | 0, white | `left`, `right`, `top`, `bottom`, `between_children` and `color`. In the scene file only. |

## Text {#text}

| Field            | Default | Description                                           |
| ---------------- | ------- | ----------------------------------------------------- |
| `text`           | Empty   | The text                                              |
| `font_path`      | Nunito  | A `.ttf` or `.otf` file                               |
| `font_bold`      | No      | Bold                                                  |
| `font_italic`    | No      | Italic                                                |
| `font_size`      | 24      | In the scene file only, like the fields below         |
| `letter_spacing` | 0       | Space between letters                                 |
| `line_height`    | 0       | Height of a line. 0 uses that of the font.            |
| `wrap_mode`      | 0       | 0 wraps between words, 1 only at line breaks, 2 never |
| `text_alignment` | 0       | 0 left, 1 center, 2 right                             |

The default font is an engine file. Copy a font into the project before [[exporting|exporting the game]].

## Image {#image}

| Field          | Default | Description           |
| -------------- | ------- | --------------------- |
| `texture_path` | Empty   | Image to draw         |
| `rotation`     | 0       | Rotation of the image |

## Button {#button}

| Field    | Default | Description                                                                        |
| -------- | ------- | ---------------------------------------------------------------------------------- |
| `toggle` | No      | The button stays pressed until it is pressed again                                 |
| `group`  | 0       | Among the toggle buttons with the same group, one is pressed at a time. 0 is none. |

C++ code can connect to the signals of a button: see [[signals-and-events#ui-signals]].

## Foldable tree item {#tree}

A `UIFoldableTreeItem` is a row of 24 pixels followed by its children, one under the other and indented. A line runs
down from under the arrow of the row, with a short line to each child. The arrow folds and unfolds the children; it is
hidden while there are none.

| Field         | Default     | Description                                      |
| ------------- | ----------- | ------------------------------------------------ |
| `open`        | Yes         | The children are shown                           |
| `indent`      | 16          | Space before the children, in pixels             |
| `show_guides` | Yes         | Draws the lines between the row and its children |
| `guide_color` | Black, 25 % | Color of the lines                               |

In C++, `getTitleButton()` holds the labels and icons of the row, `getTrailing()` holds buttons placed at the right end of
the row, and children go in `getChildContainer()`. `setOpen()` and `isOpen()` fold and unfold it.

## Text fields {#input}

`UIInput` and its variants have these fields: `text`, `placeholder`, `input_type` (Text, Int or Float; saved as 0, 1 and
2), `multiline`, `read_only`, `password`, `max_length` (0 for no limit), `font_size`, `font_path`, `text_color`,
`placeholder_color`, `caret_color`, `selection_color`, `background_color` and `focus_color`.

## Known issues {#known-issues}

- UI entities that a scene saved by an older version holds outside a canvas are no longer drawn, and the scene editor
  cannot move an entity to another parent. In the scene file, put them in the `children` of an entity of type
  `Entity::UICanvas`.
- On a canvas that is scaled by the stretch mode, the box of a text field given to the system for an input method editor
  is in canvas coordinates, not window coordinates.
- The default font is missing from exported games, unless the project contains it: see [[exporting#checklist]].
