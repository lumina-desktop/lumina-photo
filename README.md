# lumina-photo

`lumina-photo` is the image viewer of the Lumina Desktop.


![](./images/lumina-photo.png)

### This requires liblumina @ https://github.com/lumina-desktop/liblumina


## Functions

- Show jpg, png, webp, and gif images. Animated gif images play.
- Open one image, then go through all the images in its directory.
- Zoom, move, and rotate the image. Show the image in full screen.
- Show a filmstrip of the directory. Sort the images by name, date, size, or type.
- Change the directory in a directory tree at the left edge of the window.
- Show a slideshow, or always show the newest image of the directory.
- Crop an image: free form, square (1:1), or a display resolution.
- Convert an image to a different format.
- Adjust the colors of an image in the edit panel, and rename the image file.


## Necessary Software

- Qt 6 (Core, Gui, Widgets, Svg, PrintSupport, LinguistTools)
- LibLumina 6.0
- CMake 3.16 or later
- pkg-config
- libjpeg-turbo
- `exiftool` (optional, for the metadata panel)

## Build

```
cmake -S . -B ~/build/lumina-photo \
      -DCMAKE_PREFIX_PATH=$HOME/lumina-dev \
      -DCMAKE_INSTALL_PREFIX=$HOME/lumina-dev
cmake --build ~/build/lumina-photo -j
~/build/lumina-photo/lumina-photo
```

`$HOME/lumina-dev` is the directory where LibLumina is installed.

## Install

```
./dev-install.sh
```

The script builds the program and installs it in `/usr/local`.
Do not start the script with `sudo`. The script asks for the password when it is necessary.

To install in a different directory, give the directory as an argument:

```
./dev-install.sh ~/.local
```

If LibLumina is not in `$HOME/lumina-dev`, set the variable `LUMINA_DEV` to the correct directory.

## Start

```
lumina-photo image.png
lumina-photo image1.png image2.jpg
lumina-photo directory
```

- One image: the program shows the image and can go through its directory.
- Two or more images: the program shows only these images.
- A directory: the program shows the images of the directory.

Each start of the program opens a new window.

Without an image, the window has its default size.
With an image, the window has the size that shows the image at 100%.
If the image needs the full width or the full height of the screen, the program starts with a maximized window.

## Mouse

| Operation | Result |
| --- | --- |
| Turn the wheel | Zoom |
| Ctrl and turn the wheel | Zoom in small steps |
| Alt and turn the wheel | Next or previous image |
| Move the slider in the status bar | Zoom |
| Double-click | Fit to the window, or normal size |
| Drag, image larger than the window | Move the image in the window |
| Drag, image fits in the window | Give the image file to a different program |
| Ctrl and drag | Give the image file to a different program |
| Drop a file on the image | Open the file |
| Drop a file on the filmstrip | Copy the file into the open directory |
| Drag a thumbnail out of the filmstrip | Give the image file to a different program |

The setting "Swap wheel keys" in the Settings dialog exchanges the two keys:
Alt and the wheel zooms in small steps, Ctrl and the wheel shows the next or previous image.

## Keyboard

| Key | Result |
| --- | --- |
| Left, Right | Previous or next image |
| Home, End | First or last image |
| Ctrl++, Ctrl+- | Zoom in or zoom out |
| F11 | Full screen. Escape stops full screen. |
| T | Filmstrip |
| I | Metadata panel |
| D | Directory tree |
| K | Lock the zoom and the position for images of the same size |
| R | Keep the file list up to date |
| F5 | Slideshow |
| L | Always show the newest image |
| Ctrl+Left, Ctrl+Right | Rotate left or right |
| C | Crop |
| E | Edit panel |
| Ctrl+E | Convert |
| Ctrl+O | Open |
| Ctrl+S | Save as |
| Ctrl+P | Print |
| Ctrl+Q | Exit |

## Directory tree

The D key, the tree button on the toolbar, or "Directory Tree" in the View menu moves the directory
tree into the window from the left edge. The panel is hidden when the program starts.

- The tree opens at the directory of the image that is shown, and that directory is selected.
- A click on a directory opens it and shows its first image.
- A click on the arrow of a directory shows or hides its subdirectories. The tree starts at `/`,
  thus you can go up and down in the full file system.
- Hidden directories are included.
- If a directory has no images, a message in the status bar tells you.

## Edit panel

The E key, the pencil button on the toolbar, or "Edit Panel" in the View menu moves the edit panel
into the window from the right edge. The panel is hidden when the program starts.

| Control | Result |
| --- | --- |
| Rotate Left, Rotate Right, Save Rotation | The same functions as in the View menu |
| Crop | Starts or stops the crop. The C key does the same. |
| Contrast, Brightness, Saturation | Change the full image |
| Warmth | Color temperature. Right makes the image warmer (more red, less blue), left makes it cooler. |
| Cyan - Red, Magenta - Green, Yellow - Blue | Color balance |
| Lighten Shadows | Gives more light to all dark areas |
| Deep Shadows | Gives more light to the darkest areas only |
| Darken Highlights | Makes bright areas darker |
| Contrast Correction | Stretches the brightness range automatically. The slider sets how much. |
| Sharpen | Makes edges sharper |
| Check box of a row | Switches that adjustment on or off. The value stays, thus you can compare. |
| Reset | Sets all values back |
| Save Image... | Saves the image with the adjustments. The default is a new file with `_edited` in its name. |
| Save Adjustments | Writes the values to a text file with the name of the image and `.txt` (`sunset.jpg.txt`) |
| Load Last | Applies the values that were saved most recently |
| Load from File... | Applies the values of an adjustments file |
| Rename | Type a new file name and press Enter to rename the image file |

- The adjustments are shown only while the panel is open. Close the panel to see the original image.
- Each image starts with the neutral values. To use the values of one image on a different image,
  save the adjustments, go to the other image, and select "Load Last".
- While adjustments are shown, "Save as", print, convert, crop, and "Save Rotation" include them.
- The adjustments file is a text file with one `key=value` line for each value.

## License

3-clause BSD license.
