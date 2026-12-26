# Terrain art brief

For whoever paints the land of Curator World, person or image model. It says what to paint, how the game puts it together, and which mistakes were already made, so that none of them comes back. `STYLE.md` next to this file holds the general rules; where the two differ, this file wins for terrain.

## 1. What the game is

A 2D pixel-art role-playing game set in 1996 in Teresina (Piaui, north-east Brazil), Japan and the United States. The player walks, cycles and drives over one continuous land per country. The screen shows 640 x 480 pixels, about 20 x 15 tiles of 32 pixels. The hero is 62 pixels tall. The land comes first and without houses: sea, rivers, fields, woods, hills, mountains, deserts, roads.

The quality the owner wants is that of a hand-painted commercial game: the painted house collection, `reference_sheet.png`. The land must never look poorer than the houses that will stand on it.

## 2. The camera

One slanted view everywhere. In picture pixels:

- one step east = 1 right and 1/8 down. Everything that runs along the street falls gently to the right.
- one step north = 1/2 right and 1 up.
- up = up. Trunks, posts, cliff edges and falling water are vertical.

We look from the south-east and from above: the south face, the east face and the top of things are visible, the north and west faces never. No vanishing point: things do not get smaller or closer together with distance, parallel lines stay parallel. Light comes from the upper left; shadows on the ground fall to the right and slightly up, one flat violet-dark tone.

## 3. How the land is put together

The computer knows for every tile what lies there and how high it is. It paints a section of 40 x 30 tiles (a leaning picture of 1760 x 1120 pixels) in this order:

1. **Ground**: a repeating picture per kind of ground (meadow, wood floor, sand, dry earth, snow ..), 512 x 512 game pixels, laid from one origin for the whole country so that sections join without a seam. Kinds meet along ragged edges with loose tufts.
2. **Water**: a repeating picture for sea, clear river and brown river; the computer adds depth steps, foam and banks.
3. **Cliffs**: every terrace is exactly 68 pixels high. The computer takes the wall from a strip 68 pixels high that repeats from left to right, and hangs it column by column below the edge of the terrace. The strip is therefore painted **straight from the front, level, without any slant**; the slant comes from the edge.
4. **Roads, trails, rails, bridges, steps**: drawn along curved lines by the computer over these grounds.
5. **Things that stand**: trees, bushes, rocks, logs. Separate pictures with nothing around them, set down on one point, the middle of the foot. They are sorted by that point, sway in the wind and hide the player behind them.

So the painter supplies three sorts of pictures: **sheets of standing things**, **ground swatches** and **wall strips**. The computer places them. A whole painted landscape is of no use, however beautiful.

## 4. What every picture must obey

### Sheets of standing things
- 1376 x 768 picture pixels, 2 to 3 of them to one game pixel. At most eight things in two rows of four, all of similar height: trees with trees, undergrowth and stones on a sheet of their own.
- Each thing alone, with wide empty space on all sides; no thing touches, overlaps or shades another.
- Background: one flat plain magenta (#FF00FF), or cyan (#00FFFF) for a sheet with pink or red flowers, nothing else. No ground, no grass patch under the trunk, no cast shadow, no frame, no numbers, no captions.
- One common scale over the whole sheet, given in the job as a height for each thing.
- The foot of every trunk is visible and ends in roots, so that the tree stands.
- Variants of one species differ in **silhouette**: height, lean, number of boughs, gaps in the crown, a dead branch. The same tree in another colour is not a variant.

### Ground swatches
- 1024 x 1024 picture pixels for 512 x 512 game pixels. Seen from above without any slant (the computer places it), filling the whole square, evenly lit, no horizon, no large single object, no path, no border.
- Detail comes in clusters with calm areas between: tufts, a few flowers, pebbles, leaves. About a quarter of the area carries detail; the rest is two close tones.
- Nothing that catches the eye twice when the picture repeats: no lone big stone, no single red flower.

### Wall strips
- 1376 x 272 picture pixels for 344 x 68 game pixels, rock from edge to edge, no sky, grass or ground above or below.
- A level band seen from the front: top edge at the top, foot at the bottom, the left end continues into the right end.
- Big shapes first: slabs, ledges and cracks 20 to 60 game pixels wide and unequal, then few small chips. Lit at the top, dark at the foot.

### Mountains
- A summit is one large painted piece that stands like a tree: Fuji 660 x 350 game pixels, alpine peaks, buttes, sandstone domes. Terraces of cliffs are its foothills only. Snow exists on painted summits, never as a flat area of ground.

### All
- Pixel art: crisp clusters on one square grid, one dark warm outline (#2C1C26) round standing things only, never round ground; four to five flat tones per material; shade turns violet, light turns yellow. No blur, gradient, dithering or noise. No writing of any kind.

## 5. Colours

| land | light | middle | shade | remark |
|---|---|---|---|---|
| meadow, Brazil | #A9BE4E | #86A53F | #5F8240 | warm, sun-bleached, never neon lime |
| meadow, Japan | #93B85C | #6F9C50 | #4C7A50 | cooler, moister |
| prairie, US | #C8BE6A | #A8A353 | #7C8448 | dry gold-green |
| wood floor | #7F8F48 | #566F3E | #3A5242 | leaf litter in ochre |
| caatinga, scrub | #D0B273 | #B08F55 | #7F6A4A | grey-white twigs, few green leaves |
| moss / bamboo litter, Japan | #8CB058 / #A9A268 | #5E8B4A / #7A7A4C | #3C6344 / #4C5A42 | |
| foliage, Brazil / Japan / US | #B8C74E / #93B85C / #B8C25A | #86A53F, #567B3E / #66914C, #42694A / #7E9648, #4F6B42 | #35503E / #2D4542 / #334242 | |
| red earth, Brazil | #D9824F | #B95E38 | #83403A | |
| desert, US | #E8B47C | #D08F5E | #9A6150 | |
| beach, dunes | #F7E4B2 | #E9CB8C | #C49F72 | |
| snow | #F4F7FA | #CFDCEE | #93A8D2 | never plain white |
| rock grey / red / ochre | #B4AEB0 / #DB8F62 / #D8B27A | #857F8C / #AD5E46 / #AD8455 | #55506A / #6F3B44 / #735650 | |
| sea, lake, Parnaiba | #6CC4CC / #58A7B4 / #A3A075 | #2C93B4 / #2F7F9A / #7F7F5E | #1F6A94 / #245F7E / #5C5F50 | |

## 6. Mistakes already made. Do not repeat them

What the owner rejected, and the rule that follows:

1. **Art drawn by code looked trashy.** Painted pictures only; the computer cuts, places and shades.
2. **"Everything looks flat."** Front views and side views set on the slanted ground look like stickers. Standing things show their top and right-hand side.
3. **Pictures with a vanishing point "don't fit the style".** Machines and shelves shrank into the distance. Parallel lines stay parallel.
4. **"Houses and cars are too repetitive", "trees being all the same look weird and undetailed".** Two of the same side by side are noticed at once. Every species needs at least three silhouettes, every wood at least five species and an undergrowth of ferns, saplings, stumps and stones.
5. **Japan "looks like a version of Teresina"; "in the US you have metro de Teresina lol".** Each country has its own plants, rocks and earth. Never reuse one country's tree or sign in another. No writing at all in terrain art.
6. **"The street ends in the middle of nowhere", the place changes when one crosses an edge.** Pictures that have to repeat must really continue at their edges.
7. **"The road looks as if it were in the sky."** Everything must lie on the same slanted ground; nothing levels out towards the horizontal.
8. **Trees sat in houses, houses on top of each other, cars on the pavement.** The size stated in the job is binding, because the game reserves exactly that space.
9. **Giant handhelds and fridges on the street.** Scale is measured against the hero, 62 pixels tall. If in doubt, compare.
10. **"Some very well detailed, some very trashy."** All pictures of a set have the same amount of detail and the same size of pixel.
11. **Grass came out as neon lime, snow as a white hole, water as one flat blue** (outside review of the first land). Use the colours of section 5, three tones each at least.
12. **Fine crinkled lines on the cliffs** read as noise. Large slabs, few lines, a light rim, a dark foot.
13. **"Trees are ugly and look the same"**, said again after five species had been mixed: each was still one round ball on a stick. A crown is many leaf clumps of different size, front ones lit and back ones dark, with gaps, boughs and a broken, lopsided outline. The finish to reach is the big street tree beside the boy in the reference picture.
14. **"Is that snow?"** A white disc on top of ring-shaped terraces is not a mountain. See Mountains above.
15. **Flowering trees everywhere** made a wood look like a box of sweets. One in fifteen at most; blossom and red autumn leaves do not stand in the same wood.

What went wrong technically with image models:

16. A ground shadow or a patch of grass under the thing makes it impossible to set it down elsewhere. Leave it away.
17. A grey, white or checkered backdrop instead of the flat colour asked for cost hours of cutting. A drawn checkerboard is not transparency.
18. Cyan or magenta spilled into the outline. Keep the outline dark and closed.
19. Things on a sheet touched each other and were cut as one. Wide gaps.
20. Pixels of different size in one picture, or blurred ones, turn to mud when reduced to the game's grid.
21. The model added people, birds, writing, frames or a second row that nobody asked for. Exactly the list, nothing else.
22. The model levelled out slanted lines towards the corners. Check first and last line of the picture against each other.
23. The picture was answered with a description, a script that draws shapes or several versions. One picture from the image tool, then stop.
24. Seamless pictures were promised and did not join. We make them join ourselves; what helps is even light and no large single object.
25. The whole reference sheet as an example made the model copy its dark backdrop, headings and Brazilian palms. Give one clean crop.
26. A list of forbidden things ("no birds, no people") makes the model paint them. Say what is there. Order of a prompt: technique and pixel size; format, view and backdrop; the numbered list; colours; one short closing line.
27. Numbers for the camera ("1/8 down") come out as crooked grids. Say: high 3/4 view, parallel lines stay parallel, trunks vertical, tops and right-hand sides visible, light from the upper left.

## 7. How a picture gets into the game

1. It arrives as PNG, usually 1024 to 1376 pixels wide. The job states how many picture pixels make one game pixel.
2. `ingest.py` cuts the flat colour away, separates the things by their gaps and takes the middle of every art pixel, at most 40 colours. No filters.
3. Swatches are made to repeat by joining opposite edges along the least visible line, then checked in a field of 3 x 3.
4. Name, foot and width go to `world/cidade.json`, the picture to `assets/cidade` (things) or `assets/chao` (ground, walls).
5. A test landscape of four sections per country is put together and looked at in the size of the game, by day and by night.

## 8. When is a picture good?

- Filled with one colour, each thing is still recognised by its outline, and no two outlines on the sheet are alike.
- Beside the hero (62 pixels) the size is right.
- Laid out in 3 x 3, a swatch shows neither seam nor pattern.
- Set beside `reference_sheet.png`, nobody can say which of the two was painted later.
- It could not have been taken for another country.
