# imgconv

`imgconv` converts an input image to a DDS texture with a full mipmap chain.

It uses the stb headers included in this repository:

- `stb_image.h` for image loading
- `stb_image_resize2.h` for mipmap generation
- `stb_dxt.h` for block compression

## Features

- Input image is the first positional argument.
- Output DDS path is required via `-o`.
- Supports `DXT1`, `DXT3`, and `DXT5` compression.
- Generates mipmaps down to `1x1`.
- Can disable mipmap generation via `--no-mips`.
- Optional high-quality DXT compression mode.

## Build

```bash
cmake -S . -B build
cmake --build build -j
```

The executable will be created at `build/imgconv`.

## Usage

```bash
./build/imgconv <input-image> -o <output.dds> [-f dxt1|dxt3|dxt5] [-q] [--no-mips]
```

### Arguments

- `<input-image>`: source image path (must be the first argument)
- `-o <path>`: output DDS file path (required)
- `-f <format>`: compression format, one of:
	- `dxt1` (default)
	- `dxt3`
	- `dxt5`
- `-q`: high quality compression (`STB_DXT_HIGHQUAL`), slower but often better quality
- `--no-mips`: write only the base level (no mipmap chain)
- `-h`, `--help`: print usage help

`dx1` is accepted as an alias for `dxt1`.

## Examples

Default format (`dxt1`):

```bash
./build/imgconv albedo.png -o albedo.dds
```

Use DXT3:

```bash
./build/imgconv albedo.png -o albedo_dxt3.dds -f dxt3
```

Use DXT5 with high-quality mode:

```bash
./build/imgconv albedo.png -o albedo_dxt5.dds -f dxt5 -q
```

Disable mipmap generation:

```bash
./build/imgconv albedo.png -o albedo_nomips.dds --no-mips
```

## Notes

- Input is always converted to RGBA internally before compression.
- Non-multiple-of-4 dimensions are supported; edge texels are replicated per compression block.
- DDS output is a classic FourCC DDS (`DXT1`/`DXT3`/`DXT5`) with mipmap metadata.

## Exit Behavior

- Returns `0` on success.
- Returns non-zero and prints an error message on failure (invalid args, I/O issues, image load errors, or mip generation/compression failures).
