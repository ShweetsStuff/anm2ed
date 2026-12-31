# Changelog

Notes for the next release go under "Unreleased". `release.sh` moves them under the new version and publishes them as the release's text.

## Unreleased

## 3.2.0 (2026-12-30)

### Fixes

* Fixed GIF, WebM, OGV and MP4 renders always failing on Windows.
* Fixed the editor closing by itself on Windows after a while, often during a render.

## 3.1.0 (2026-12-22)

### Features

* Animation layers! A layer can play another animation, from the same file or from a linked library (another .anm2), with loop/once/hold per keyframe. Double-click one in the timeline to edit the child in place. They're flattened into plain layers for the game on save.
* SVG spritesheets. They stay sharp when zoomed, can be packed and merged, and can be rasterized into PNGs.
* New frame properties: Depth (change a layer's draw order for part of an animation), Blur (Flash's blur filter) and an alpha color offset.
* Triggers can hold several events.
* Documents can be saved as human-readable JSON (Save as JSON, in Configure).
* Isaac Compatibility can now Convert and Save: depth, skew, blur and shaders are converted into something the game can show.
* Command line: `anm2ed info|frame|render|convert|version`, for working with animations without opening the editor.

### Tweaks

* Another big internal rewrite, with faster loading and lower CPU use while idle.
* Shear is now called Skew.
* Remove now works on items in use, and asks first, listing what goes with them. Remove Unused is gone.
* Packing keeps same-sized regions in reading order, unless that wastes too much space.
* Open Directory selects the file in the file manager.
* Split works on every selected frame.
* Saves always write paths with forward slashes, and leave out default tints and color offsets.

### Fixes

* Fixed a full disk leaving a truncated save that was reported as a success.
* Fixed animations playing in slow motion when drawing couldn't keep up.
* Fixed trigger sounds cutting each other off, or playing more than once per frame.
* Fixed the placement of triggers when merging animations.
