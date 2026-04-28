#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb_image_resize2.h"

#define STB_DXT_IMPLEMENTATION
#include "stb_dxt.h"

typedef enum dds_format
{
    DDS_FMT_DXT1,
    DDS_FMT_DXT3,
    DDS_FMT_DXT5,
    DDS_FMT_A8R8G8B8,
    DDS_FMT_X8R8G8B8,
    DDS_FMT_R5G6B5
} dds_format;

typedef struct dds_pixel_format
{
    uint32_t size;
    uint32_t flags;
    uint32_t fourcc;
    uint32_t rgb_bit_count;
    uint32_t r_mask;
    uint32_t g_mask;
    uint32_t b_mask;
    uint32_t a_mask;
} dds_pixel_format;

typedef struct dds_header
{
    uint32_t size;
    uint32_t flags;
    uint32_t height;
    uint32_t width;
    uint32_t pitch_or_linear_size;
    uint32_t depth;
    uint32_t mip_map_count;
    uint32_t reserved1[11];
    dds_pixel_format ddspf;
    uint32_t caps;
    uint32_t caps2;
    uint32_t caps3;
    uint32_t caps4;
    uint32_t reserved2;
} dds_header;

_Static_assert(sizeof(dds_header) == 124, "DDS header must be 124 bytes");
_Static_assert(sizeof(dds_pixel_format) == 32, "DDS pixel format must be 32 bytes");

#define DDS_MAGIC 0x20534444u

#define DDSD_CAPS 0x00000001u
#define DDSD_HEIGHT 0x00000002u
#define DDSD_WIDTH 0x00000004u
#define DDSD_PITCH 0x00000008u
#define DDSD_PIXELFORMAT 0x00001000u
#define DDSD_MIPMAPCOUNT 0x00020000u
#define DDSD_LINEARSIZE 0x00080000u

#define DDSCAPS_COMPLEX 0x00000008u
#define DDSCAPS_TEXTURE 0x00001000u
#define DDSCAPS_MIPMAP 0x00400000u

#define DDPF_FOURCC 0x00000004u
#define DDPF_RGB 0x00000040u
#define DDPF_ALPHAPIXELS 0x00000001u

#define STBIR_LAYOUT_RGBA ((stbir_pixel_layout)4)

static uint32_t make_fourcc(char a, char b, char c, char d)
{
    return ((uint32_t)(uint8_t)a) |
           ((uint32_t)(uint8_t)b << 8) |
           ((uint32_t)(uint8_t)c << 16) |
           ((uint32_t)(uint8_t)d << 24);
}

static int max_int(int a, int b)
{
    return a > b ? a : b;
}

static int min_int(int a, int b)
{
    return a < b ? a : b;
}

static int count_mips(int width, int height)
{
    int levels = 1;
    while (width > 1 || height > 1)
    {
        width = max_int(1, width / 2);
        height = max_int(1, height / 2);
        ++levels;
    }
    return levels;
}

static size_t compressed_level_size(int width, int height, dds_format fmt)
{
    int blocks_x = (width + 3) / 4;
    int blocks_y = (height + 3) / 4;
    int block_bytes = (fmt == DDS_FMT_DXT1) ? 8 : 16;
    return (size_t)blocks_x * (size_t)blocks_y * (size_t)block_bytes;
}

static int is_compressed_format(dds_format fmt)
{
    return fmt == DDS_FMT_DXT1 || fmt == DDS_FMT_DXT3 || fmt == DDS_FMT_DXT5;
}

static int bytes_per_pixel(dds_format fmt)
{
    if (fmt == DDS_FMT_R5G6B5)
    {
        return 2;
    }
    return 4;
}

static size_t uncompressed_level_size(int width, int height, dds_format fmt)
{
    return (size_t)width * (size_t)height * (size_t)bytes_per_pixel(fmt);
}

static size_t level_size(int width, int height, dds_format fmt)
{
    if (is_compressed_format(fmt))
    {
        return compressed_level_size(width, height, fmt);
    }
    return uncompressed_level_size(width, height, fmt);
}

static void write_dxt3_alpha_block(uint8_t out_alpha[8], const uint8_t block_rgba[64])
{
    int y;
    for (y = 0; y < 4; ++y)
    {
        uint16_t row = 0;
        int x;
        for (x = 0; x < 4; ++x)
        {
            int alpha = block_rgba[(y * 4 + x) * 4 + 3];
            int q = (alpha * 15 + 127) / 255;
            row |= (uint16_t)(q & 0x0F) << (x * 4);
        }
        out_alpha[y * 2 + 0] = (uint8_t)(row & 0xFF);
        out_alpha[y * 2 + 1] = (uint8_t)((row >> 8) & 0xFF);
    }
}

static int write_compressed_level(FILE *out, const uint8_t *rgba, int width, int height, dds_format fmt, int dxt_mode)
{
    int blocks_x = (width + 3) / 4;
    int blocks_y = (height + 3) / 4;
    int by;

    for (by = 0; by < blocks_y; ++by)
    {
        int bx;
        for (bx = 0; bx < blocks_x; ++bx)
        {
            uint8_t block_rgba[64];
            uint8_t out_block[16];
            int py;

            for (py = 0; py < 4; ++py)
            {
                int px;
                for (px = 0; px < 4; ++px)
                {
                    int sx = min_int(bx * 4 + px, width - 1);
                    int sy = min_int(by * 4 + py, height - 1);
                    const uint8_t *src = rgba + (size_t)(sy * width + sx) * 4;
                    uint8_t *dst = block_rgba + (py * 4 + px) * 4;
                    dst[0] = src[0];
                    dst[1] = src[1];
                    dst[2] = src[2];
                    dst[3] = src[3];
                }
            }

            if (fmt == DDS_FMT_DXT1)
            {
                stb_compress_dxt_block(out_block, block_rgba, 0, dxt_mode);
                if (fwrite(out_block, 1, 8, out) != 8)
                {
                    return 0;
                }
            }
            else if (fmt == DDS_FMT_DXT3)
            {
                write_dxt3_alpha_block(out_block, block_rgba);
                stb_compress_dxt_block(out_block + 8, block_rgba, 0, dxt_mode);
                if (fwrite(out_block, 1, 16, out) != 16)
                {
                    return 0;
                }
            }
            else
            {
                stb_compress_dxt_block(out_block, block_rgba, 1, dxt_mode);
                if (fwrite(out_block, 1, 16, out) != 16)
                {
                    return 0;
                }
            }
        }
    }

    return 1;
}

static int write_uncompressed_level(FILE *out, const uint8_t *rgba, int width, int height, dds_format fmt)
{
    int y;
    for (y = 0; y < height; ++y)
    {
        int x;
        for (x = 0; x < width; ++x)
        {
            const uint8_t *src = rgba + (size_t)(y * width + x) * 4;
            if (fmt == DDS_FMT_A8R8G8B8)
            {
                uint8_t out_px[4];
                out_px[0] = src[2];
                out_px[1] = src[1];
                out_px[2] = src[0];
                out_px[3] = src[3];
                if (fwrite(out_px, 1, 4, out) != 4)
                {
                    return 0;
                }
            }
            else if (fmt == DDS_FMT_X8R8G8B8)
            {
                uint8_t out_px[4];
                out_px[0] = src[2];
                out_px[1] = src[1];
                out_px[2] = src[0];
                out_px[3] = 0;
                if (fwrite(out_px, 1, 4, out) != 4)
                {
                    return 0;
                }
            }
            else
            {
                uint16_t v = (uint16_t)(((uint16_t)(src[0] >> 3) << 11) |
                                        ((uint16_t)(src[1] >> 2) << 5) |
                                        ((uint16_t)(src[2] >> 3)));
                uint8_t out_px[2];
                out_px[0] = (uint8_t)(v & 0xFF);
                out_px[1] = (uint8_t)((v >> 8) & 0xFF);
                if (fwrite(out_px, 1, 2, out) != 2)
                {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static const char *format_name(dds_format fmt)
{
    if (fmt == DDS_FMT_DXT1)
    {
        return "DXT1";
    }
    if (fmt == DDS_FMT_DXT3)
    {
        return "DXT3";
    }
    if (fmt == DDS_FMT_DXT5)
    {
        return "DXT5";
    }
    if (fmt == DDS_FMT_A8R8G8B8)
    {
        return "A8R8G8B8";
    }
    if (fmt == DDS_FMT_X8R8G8B8)
    {
        return "X8R8G8B8";
    }
    return "R5G6B5";
}

static int str_ieq(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0')
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
        {
            return 0;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static int parse_format(const char *s, dds_format *out_fmt)
{
    if (str_ieq(s, "dxt1") || str_ieq(s, "dx1") || str_ieq(s, "dxt1a") ||
        str_ieq(s, "D3DFMT_DXT1") || str_ieq(s, "D3DFMT_DXT1A"))
    {
        *out_fmt = DDS_FMT_DXT1;
        return 1;
    }
    if (str_ieq(s, "dxt3") || str_ieq(s, "D3DFMT_DXT3"))
    {
        *out_fmt = DDS_FMT_DXT3;
        return 1;
    }
    if (str_ieq(s, "dxt5") || str_ieq(s, "D3DFMT_DXT5"))
    {
        *out_fmt = DDS_FMT_DXT5;
        return 1;
    }
    if (str_ieq(s, "a8r8g8b8") || str_ieq(s, "D3DFMT_A8R8G8B8") || str_ieq(s, "rgba8") || str_ieq(s, "uncompressed"))
    {
        *out_fmt = DDS_FMT_A8R8G8B8;
        return 1;
    }
    if (str_ieq(s, "x8r8g8b8") || str_ieq(s, "D3DFMT_X8R8G8B8"))
    {
        *out_fmt = DDS_FMT_X8R8G8B8;
        return 1;
    }
    if (str_ieq(s, "r5g6b5") || str_ieq(s, "D3DFMT_R5G6B5"))
    {
        *out_fmt = DDS_FMT_R5G6B5;
        return 1;
    }
    return 0;
}

static void print_usage(const char *exe)
{
    fprintf(stderr,
            "Usage: %s <input-image> -o <output.dds> [-f <format>] [-q] [--no-mips] [--no-compression]\n"
            "  <input-image>  First positional argument.\n"
            "  -o <path>      Output DDS path.\n"
            "  -f <format>    dxt1, dxt1a, dxt3, dxt5, a8r8g8b8, x8r8g8b8, r5g6b5,\n"
            "                 and D3DFMT_* names for the same formats.\n"
            "  -q             High quality compression (only affects DXT).\n"
            "  --no-mips      Disable mipmap generation.\n"
            "  --no-compression  Alias for -f D3DFMT_A8R8G8B8.\n",
            exe);
}

int main(int argc, char **argv)
{
    const char *input_path;
    const char *output_path = NULL;
    dds_format fmt = DDS_FMT_DXT1;
    int dxt_mode = STB_DXT_NORMAL;
    int generate_mips = 1;
    int width;
    int height;
    int channels;
    unsigned char *base_pixels;
    unsigned char *level_pixels;
    int level_pixels_from_stbi = 1;
    int mip_count;
    FILE *out;
    dds_header hdr;
    uint32_t magic = DDS_MAGIC;
    int level;
    int level_w;
    int level_h;

    if (argc < 4)
    {
        print_usage(argv[0]);
        return 1;
    }

    if (argv[1][0] == '-')
    {
        fprintf(stderr, "Error: input image must be the first positional argument.\n");
        print_usage(argv[0]);
        return 1;
    }
    input_path = argv[1];

    {
        int i = 2;
        while (i < argc)
        {
            if (strcmp(argv[i], "-o") == 0)
            {
                if (i + 1 >= argc)
                {
                    fprintf(stderr, "Error: -o requires a path.\n");
                    return 1;
                }
                output_path = argv[i + 1];
                i += 2;
            }
            else if (strcmp(argv[i], "-f") == 0 || strcmp(argv[i], "--format") == 0)
            {
                if (i + 1 >= argc)
                {
                    fprintf(stderr, "Error: -f requires dxt1, dxt3, or dxt5.\n");
                    return 1;
                }
                if (!parse_format(argv[i + 1], &fmt))
                {
                    fprintf(stderr, "Error: unsupported format '%s'.\n", argv[i + 1]);
                    return 1;
                }
                i += 2;
            }
            else if (strcmp(argv[i], "-q") == 0)
            {
                dxt_mode |= STB_DXT_HIGHQUAL;
                i += 1;
            }
            else if (strcmp(argv[i], "--no-compression") == 0)
            {
                fmt = DDS_FMT_A8R8G8B8;
                i += 1;
            }
            else if (strcmp(argv[i], "--no-mips") == 0 || strcmp(argv[i], "--no-mipmap") == 0 || strcmp(argv[i], "--no-mipmaps") == 0)
            {
                generate_mips = 0;
                i += 1;
            }
            else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0)
            {
                print_usage(argv[0]);
                return 0;
            }
            else
            {
                fprintf(stderr, "Error: unknown argument '%s'.\n", argv[i]);
                print_usage(argv[0]);
                return 1;
            }
        }
    }

    if (output_path == NULL)
    {
        fprintf(stderr, "Error: output path is required (-o <output.dds>).\n");
        return 1;
    }

    base_pixels = stbi_load(input_path, &width, &height, &channels, 4);
    if (base_pixels == NULL)
    {
        fprintf(stderr, "Error: failed to load image '%s': %s\n", input_path, stbi_failure_reason());
        return 1;
    }

    if (width <= 0 || height <= 0)
    {
        fprintf(stderr, "Error: invalid image dimensions %dx%d.\n", width, height);
        stbi_image_free(base_pixels);
        return 1;
    }

    mip_count = generate_mips ? count_mips(width, height) : 1;

    memset(&hdr, 0, sizeof(hdr));
    hdr.size = 124;
    hdr.flags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT;
    hdr.height = (uint32_t)height;
    hdr.width = (uint32_t)width;
    if (is_compressed_format(fmt))
    {
        hdr.flags |= DDSD_LINEARSIZE;
        hdr.pitch_or_linear_size = (uint32_t)level_size(width, height, fmt);
        hdr.ddspf.flags = DDPF_FOURCC;
        hdr.ddspf.fourcc = make_fourcc('D', 'X', 'T', (fmt == DDS_FMT_DXT1) ? '1' : (fmt == DDS_FMT_DXT3 ? '3' : '5'));
    }
    else
    {
        hdr.flags |= DDSD_PITCH;
        hdr.pitch_or_linear_size = (uint32_t)((size_t)width * (size_t)bytes_per_pixel(fmt));
        hdr.ddspf.flags = DDPF_RGB;
        hdr.ddspf.fourcc = 0;
        if (fmt == DDS_FMT_A8R8G8B8)
        {
            hdr.ddspf.flags |= DDPF_ALPHAPIXELS;
            hdr.ddspf.rgb_bit_count = 32;
            hdr.ddspf.r_mask = 0x00FF0000u;
            hdr.ddspf.g_mask = 0x0000FF00u;
            hdr.ddspf.b_mask = 0x000000FFu;
            hdr.ddspf.a_mask = 0xFF000000u;
        }
        else if (fmt == DDS_FMT_X8R8G8B8)
        {
            hdr.ddspf.rgb_bit_count = 32;
            hdr.ddspf.r_mask = 0x00FF0000u;
            hdr.ddspf.g_mask = 0x0000FF00u;
            hdr.ddspf.b_mask = 0x000000FFu;
            hdr.ddspf.a_mask = 0;
        }
        else
        {
            hdr.ddspf.rgb_bit_count = 16;
            hdr.ddspf.r_mask = 0x0000F800u;
            hdr.ddspf.g_mask = 0x000007E0u;
            hdr.ddspf.b_mask = 0x0000001Fu;
            hdr.ddspf.a_mask = 0;
        }
    }
    hdr.mip_map_count = 0;
    hdr.ddspf.size = 32;
    hdr.caps = DDSCAPS_TEXTURE;
    if (mip_count > 1)
    {
        hdr.flags |= DDSD_MIPMAPCOUNT;
        hdr.mip_map_count = (uint32_t)mip_count;
        hdr.caps |= DDSCAPS_COMPLEX | DDSCAPS_MIPMAP;
    }

    out = fopen(output_path, "wb");
    if (out == NULL)
    {
        fprintf(stderr, "Error: failed to open output '%s' for writing.\n", output_path);
        stbi_image_free(base_pixels);
        return 1;
    }

    if (fwrite(&magic, 1, sizeof(magic), out) != sizeof(magic) ||
        fwrite(&hdr, 1, sizeof(hdr), out) != sizeof(hdr))
    {
        fprintf(stderr, "Error: failed to write DDS header to '%s'.\n", output_path);
        fclose(out);
        stbi_image_free(base_pixels);
        return 1;
    }

    level_pixels = base_pixels;
    level_w = width;
    level_h = height;

    for (level = 0; level < mip_count; ++level)
    {
        int ok = is_compressed_format(fmt) ? write_compressed_level(out, level_pixels, level_w, level_h, fmt, dxt_mode) : write_uncompressed_level(out, level_pixels, level_w, level_h, fmt);

        if (!ok)
        {
            fprintf(stderr, "Error: failed while writing mip level %d.\n", level);
            fclose(out);
            if (level_pixels_from_stbi)
            {
                stbi_image_free(level_pixels);
            }
            else
            {
                free(level_pixels);
            }
            return 1;
        }

        if (level + 1 < mip_count)
        {
            int next_w = max_int(1, level_w / 2);
            int next_h = max_int(1, level_h / 2);
            unsigned char *next_pixels = (unsigned char *)malloc((size_t)next_w * (size_t)next_h * 4);
            if (next_pixels == NULL)
            {
                fprintf(stderr, "Error: out of memory while generating mipmaps.\n");
                fclose(out);
                if (level_pixels_from_stbi)
                {
                    stbi_image_free(level_pixels);
                }
                else
                {
                    free(level_pixels);
                }
                return 1;
            }

            if (stbir_resize_uint8_linear(level_pixels, level_w, level_h, 0,
                                          next_pixels, next_w, next_h, 0,
                                          STBIR_LAYOUT_RGBA) == NULL)
            {
                fprintf(stderr, "Error: failed to generate mip level %d.\n", level + 1);
                free(next_pixels);
                fclose(out);
                if (level_pixels_from_stbi)
                {
                    stbi_image_free(level_pixels);
                }
                else
                {
                    free(level_pixels);
                }
                return 1;
            }

            if (level_pixels_from_stbi)
            {
                stbi_image_free(level_pixels);
            }
            else
            {
                free(level_pixels);
            }
            level_pixels = next_pixels;
            level_pixels_from_stbi = 0;
            level_w = next_w;
            level_h = next_h;
        }
    }

    if (level_pixels_from_stbi)
    {
        stbi_image_free(level_pixels);
    }
    else
    {
        free(level_pixels);
    }

    if (fclose(out) != 0)
    {
        fprintf(stderr, "Error: failed to finalize '%s'.\n", output_path);
        return 1;
    }

    printf("Wrote %s (%dx%d, %d mips, %s)\n", output_path, width, height, mip_count, format_name(fmt));
    return 0;
}
