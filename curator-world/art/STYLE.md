# Art style guide

One camera, one pixel, one light, one palette. An asset that breaks a rule here is redrawn, not filtered.

## Camera

Everything outdoors shares one 3/4 oblique view, seen at 640x480, pixel for pixel. Map axes in map pixels (32 = one tile):

| step | on screen | reads as |
|---|---|---|
| east, along the street | 1 right, 1/8 down | every kerb, eave, sill, sign and bumper steps 8:1 |
| north, away from the viewer | 1/2 right, 1 up | side walls, door mats, crosswalk ends step 1:2 |
| up | 1 up | posts, corners, trunks, people are vertical |

`place()` in [street.py](../street.py) and `cw_px`, `cw_py` in the engine are this table. They change together or not at all.

- We see the south face, the east face and the top of things. Never the west face.
- Draw in the projection. Never shear, rotate, scale or filter a finished picture.
- Things that stand (people, trees, lamps, poles) are upright. Their feet and shadows sit on the leaning ground.
- A car is drawn twice: driving west we see its tail, driving east its headlamps. A flat side view tilted to fit looks wrong at once.
- Indoors the room is seen straight from the front, as painted.

## Scale

The hero is 62 px tall and about 34 wide. A door opening is 58-62 tall and 28-32 wide. One storey is 70-90.
A hatchback is about 110 px wide and 62 tall overall. A van is about 120 x 75, a bus about 184 x 104.
A street tree is 110-150 wide and 120-165 tall. A palm is 130-190 tall. A lamp post is about 115.

## Light

- Sun from the upper left. Top planes are lightest, south faces are the local colour, east faces are in shade.
- Shade is not "darker": it turns towards violet. Light turns towards yellow.
- Shadows on the ground fall to the east (right) and slightly up, one flat tone, no gradient.
- Occlusion: one darker cluster where an eave meets a wall, where a thing meets the ground, inside every reveal.

## Line

- One dark warm line, one pixel wide, closes the silhouette: (44, 28, 38). Never black, never doubled, never blurred.
- Break it where the sun hits a top-left edge: use the darkest tone of the local colour there.
- Inside the form, separate parts with the darker tone of the local colour, not with the outline colour.
- Lines step evenly: 6:1, 1:2, 1:1, vertical. Curves step in a smooth sequence (5-3-2-1-1-2-3-5). No jaggies, no stray pixels.

## Clusters

- Colour lives in clusters of at least 2x2, usually 3 to 12 pixels, with a reason: a leaf, a tile, a chip in the paint.
- No dithering, no per-pixel noise, no gradients, no pillow shading, no random texture.
- A plain area is allowed to be plain. Put the detail at edges, openings and where the eye should go.
- Four or five tones per material. A whole prop uses 32 colours at most, fully opaque or fully clear pixels only.

## Design

- The silhouette alone must say what it is: fill it with one colour and look.
- Big shape, then two or three secondary shapes, then small accents. Unequal sizes, unequal gaps, nothing evenly spaced
  unless a factory made it.
- Every asset has one idea that makes it itself: the blue tank on the slab, the fruit hanging on long stems, the dented fender.
- Teresina, Piaui, in the nineties: warm, sunny, lived in. Clay tiles, painted plaster, iron grilles, cobogo, mango shade.

## Variety

Houses, walls, roofs and cars are not painted one by one. [modules.py](modules.py) stacks floors and roofs of the painted houses into new shapes, and [street.py](../street.py) deals shape, wall paint and roof so that no neighbour looks like another. A new painted house or car adds a whole family. Add the picture to `assets/cidade`, its feet and width to `world/cidade.json`, and its paint range to `BODY` or `WALLS`.

## Review

Each asset is looked at three ways before it goes in: at 1x beside the hero, at 4x for stray pixels, and as a flat silhouette.
