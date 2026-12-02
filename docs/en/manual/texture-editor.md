---
id: texture-editor
title: Texture editor
order: 13
description: Draw images with layers and frames, import sprite sheets, and export images.
---

# Texture editor

The [[TextureEditor|texture editor]] draws images made of layers and animation frames. Open it with **+** in the tab bar.

::: danger
`.atx` images made before the [current format](#atx) cannot be opened. Saving the blank image shown instead
[replaces the file](#known-issues).
:::

## Draw {#draw}

A new image is 64 by 64 pixels. Change its size with **Width** and **Height**, up to 65535.

| Action             | Effect                       |
| ------------------ | ---------------------------- |
| Left mouse button  | Draws or erases              |
| Right mouse button | Moves the image, by dragging |
| Scroll             | Zooms, from 0.5 to 10 times  |

- **Draw** paints with the color of the color picker, blended according to its opacity. **Erase** makes pixels
  transparent.
- **Size** is the diameter of the brush, in pixels.
- **Preview** shows the [[projects#default-scene|default scene]] of the project. It does nothing if none is set.

There is no undo.

## Layers {#layers}

| Button        | Effect                                                                            |
| ------------- | --------------------------------------------------------------------------------- |
| `+`           | Adds a layer                                                                      |
| `-`           | Deletes the layer                                                                 |
| `^` and `v`   | Move the selected layer up or down                                                |
| Hide and Show | Change whether the layer is shown. The button above the list changes all of them. |

The first layer of the list is on top.

## Animations {#animations}

An image holds one or more animations. They share the size of the image, and each has its own layers, frames, speed and
loop mode. A new image has one animation, named `default`. The row above the timeline has a button for each animation:
press it to select it.

| Control           | Effect                                                                                   |
| ----------------- | ---------------------------------------------------------------------------------------- |
| `+`               | Adds an animation of one blank frame, and selects it                                     |
| `-`               | Deletes the selected animation with its layers and frames, unless it is the only one     |
| **Add from file** | Adds the animations of another file: see [Combine sprite sheets](#combine)               |
| **Name**          | Name of the selected animation. It cannot be empty, or the name of another one.          |
| The last button   | Loop mode of the selected animation: Once, Loop, or Ping-pong, which goes back and forth |
| **FPS**           | Frames per second of the selected animation, from 1 to 240                               |

## Frames {#frames}

Every layer of an animation has the same number of frames, up to 255. In the timeline, press a cell to select its layer
and frame.

| Button                    | Effect                                                                                 |
| ------------------------- | -------------------------------------------------------------------------------------- |
| **Add Frame**             | Adds a frame at the end                                                                |
| **Delete Frame**          | Deletes the current frame, unless it is the only one                                   |
| **Play** and **Pause**    | Play the animation, with its speed and loop mode. Drawing is locked while it plays.    |
| **Previous** and **Next** | Change the current frame                                                               |
| **Onion skin**            | Shows the previous frame in red and the next one in blue, faded, under the current one |

The onion skin is only shown: it is not saved or exported, and it is hidden while the animation plays.

## Import an image {#import}

Select a `.png`, `.jpg` or `.bmp` file in the file explorer of the editor, or open it with **Open** while a texture
editor tab is active. The import window shows the image and how it is sliced: the frames that are taken are outlined,
the rest is darkened.

| Setting         | Meaning                                                                                       |
| --------------- | --------------------------------------------------------------------------------------------- |
| **Frame size**  | Width and height of a frame. A row or a column of squares is guessed as square frames.        |
| **Margin**      | Pixels before the first column and the first row                                              |
| **Spacing**     | Pixels between two columns and between two rows                                               |
| **Frame count** | Frames taken from the first one: all those found, up to 255, each time the grid changes       |
| **File name**   | Name of the `.atx` file, written next to the image                                            |

Frames are read from left to right, then from top to bottom, and only those entirely in the image are found. The result
is a single animation with a single layer. **Import** writes the `.atx` file and opens it; it never replaces an
existing file. The image itself is not changed. To import a plain image, set the frame size to the size of the image.

## Combine sprite sheets {#combine}

**Add from file** puts the animations of another file after those of the open image, so all the animations of a
character can live in a single `.atx` file. The added animations keep their own layers, frames, speed and loop mode.

- An `.atx` file adds all its animations.
- A `.png`, `.jpg` or `.bmp` file opens the [import window](#import), where the File name is replaced by the name of the
  new animation. **Add** adds it as a single animation with a single layer.

All animations share the same frame size, so it becomes the largest width and the largest height of both images: a 32
by 48 image and a 64 by 32 one give 64 by 48. Smaller frames are padded with transparent pixels around their center, the
same number on each side, with the extra pixel of an odd number on the right or at the bottom. The window says so before
anything changes. An animation whose name is already taken gets a number: `run_2`, `run_3`.

The first added animation is selected. Nothing is written until **Save**.

## Export {#export}

**Export** asks for a name and a format, and writes the file next to the open one.

| Format                 | Contents                                                                               |
| ---------------------- | -------------------------------------------------------------------------------------- |
| `.png`, `.bmp`, `.jpg` | The selected layers, blended. Frames are side by side in a single row: a sprite sheet. |
| `.atx`                 | The image with its animations, layers and frames                                       |

A sprite sheet only has the selected animation. It can be imported again with the same frame size. `.jpg` has no
transparency.

**Save** writes the open file. If it is an image, it becomes a sprite sheet of all the layers of the selected animation,
and everything else is lost.

## Use the image in a game {#use}

Write the path of an `.atx` file or an image in `texture_path`: see [[page:entities#sprite2d]]. The name of an animation
goes in `animation`. An image is drawn whole: to animate a sprite sheet, [import](#import) it.

## File explorer {#file-explorer}

The file explorer lists the files of the project. Select a file or a folder, then:

| Button         | Effect                                           |
| -------------- | ------------------------------------------------ |
| **Add File**   | Creates an empty file with the name in the field |
| **Add Folder** | Creates a folder                                 |
| **Rename**     | Renames the selected file or folder              |
| **Delete**     | Asks for confirmation, then deletes it           |

## The .atx format {#atx}

An `.atx` file holds [animations](#animations). They share the size of their frames, and each has its own layers, number
of frames, speed and loop mode.

All numbers are little-endian. The file starts with:

| Data                      | Type                    |
| ------------------------- | ----------------------- |
| `ATMOIMG` and a zero byte | 8 characters            |
| Version, 1                | 32-bit unsigned integer |

Then come chunks, up to the end of the file. Chunks with an unknown name are skipped.

| Data                       | Type                    |
| -------------------------- | ----------------------- |
| Name of the chunk          | 4 characters            |
| Size of the data, in bytes | 64-bit unsigned integer |
| Data                       |                         |

`HEAD` is the first chunk, and there is only one:

| Data   | Type                    |
| ------ | ----------------------- |
| Width  | 32-bit unsigned integer |
| Height | 32-bit unsigned integer |

There is one `ANIM` chunk for each animation:

| Data                             | Type                                                 |
| -------------------------------- | ---------------------------------------------------- |
| Length of the name, and the name | 32-bit unsigned integer, then characters             |
| Frames per second                | 32-bit decimal                                       |
| Loop mode                        | 1 byte: 0 plays once, 1 loops, 2 goes back and forth |
| Number of frames                 | 32-bit unsigned integer                              |
| Number of layers                 | 32-bit unsigned integer                              |
| Then, for each layer:            |                                                      |
| Length of the name, and the name | 32-bit unsigned integer, then characters             |
| Visible                          | 1 byte                                               |
| Pixels of each frame, row by row | Four bytes: red, green, blue, alpha                  |

## Known issues {#known-issues}

- When an `.atx` file cannot be read, the log says `Failed to load atmo image`, and the tab shows a blank image. Saving
  that tab replaces the file with the blank image.
- The **Dropdown** button is a test and has no effect.
