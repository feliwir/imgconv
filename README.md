# imgconv

`imgconv` converts an input image to a DDS texture with an optional mipmap chain.

It uses the stb headers included in this repository:

- `stb_image.h` for image loading
- `stb_image_resize2.h` for mipmap generation
- `stb_dxt.h` for block compression

## Features

- Input image is the first positional argument.
- Output DDS path is required via `-o`.
- Supports `D3DFMT_DXT1`, `D3DFMT_DXT1A`, `D3DFMT_DXT3`, `D3DFMT_DXT5`.
- Supports uncompressed `D3DFMT_A8R8G8B8`, `D3DFMT_X8R8G8B8`, and `D3DFMT_R5G6B5`.
- Generates mipmaps down to `1x1`.
- Can disable mipmap generation via `--no-mips`.
- Optional high-quality DXT compression mode.
- Includes a no-compression mode via `--no-compression`.

## Build

```bash
cmake -S . -B build
cmake --build build -j
```

The executable will be created at `build/imgconv`.

## Usage

```bash
./build/imgconv <input-image> -o <output.dds> [-f <format>] [-q] [--no-mips] [--no-compression]
```

### Arguments

- `<input-image>`: source image path (must be the first argument)
- `-o <path>`: output DDS file path (required)
- `-f <format>`: output format, one of:
	- `dxt1` (default)
	- `dxt1a`
	- `dxt3`
	- `dxt5`
	- `a8r8g8b8`
	- `x8r8g8b8`
	- `r5g6b5`
	- `D3DFMT_DXT1`
	- `D3DFMT_DXT1A`
	- `D3DFMT_DXT3`
	- `D3DFMT_DXT5`
	- `D3DFMT_A8R8G8B8`
	- `D3DFMT_X8R8G8B8`
	- `D3DFMT_R5G6B5`
- `-q`: high quality compression (`STB_DXT_HIGHQUAL`), slower but often better quality
- `--no-mips`: write only the base level (no mipmap chain)
- `--no-compression`: alias for `-f D3DFMT_A8R8G8B8`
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

Use explicit D3D format name:

```bash
./build/imgconv albedo.png -o albedo_dxt3.dds -f D3DFMT_DXT3
```

Write uncompressed DDS:

```bash
./build/imgconv albedo.png -o albedo_rgba8.dds --no-compression
```

Disable mipmap generation:

```bash
./build/imgconv albedo.png -o albedo_nomips.dds --no-mips
```

## Notes

- Input is always converted to RGBA internally before writing.
- DXT formats are written as classic FourCC DDS (`DXT1`/`DXT3`/`DXT5`).
- Uncompressed formats are written with DDS RGB masks (`A8R8G8B8`, `X8R8G8B8`, `R5G6B5`).
- Non-multiple-of-4 dimensions are supported for DXT; edge texels are replicated per compression block.

## Exit Behavior

- Returns `0` on success.
- Returns non-zero and prints an error message on failure (invalid args, I/O issues, image load errors, or mip generation/compression failures).
