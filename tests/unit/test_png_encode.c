#include "codec/png_encode.h"
#include "codec/codec.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond);                       \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int RoundTrip(const uint8_t *rgba, uint32_t width, uint32_t height, uint32_t stride)
{
    Buffer png;
    Image *decoded = NULL;
    termage_status status;
    uint32_t y;

    CHECK(Buffer_Init(&png, 0));
    status = PngEncode_RgbaToPng(rgba, width, height, stride, &png);
    CHECK(status == TERMAGE_STATUS_OK);
    CHECK(png.count > 8U);
    /* PNG signature */
    CHECK(png.data[0] == 0x89u);
    CHECK(png.data[1] == 0x50u);
    CHECK(png.data[2] == 0x4Eu);
    CHECK(png.data[3] == 0x47u);

    status = Png_Decode(NULL, png.data, png.count, &decoded);
    CHECK(status == TERMAGE_STATUS_OK);
    CHECK(decoded != NULL);
    CHECK(decoded->width == width);
    CHECK(decoded->height == height);

    for (y = 0; y < height; ++y)
    {
        const uint8_t *srcRow = rgba + (size_t)y * (size_t)stride;
        const uint8_t *dstRow = decoded->pixels + (size_t)y * (size_t)decoded->stride;

        CHECK(memcmp(srcRow, dstRow, (size_t)width * 4U) == 0);
    }

    Image_Destroy(decoded);
    Buffer_Destroy(&png);
    return 0;
}

static int TestKnown4x4(void)
{
    /* Distinct RGBA pattern so filter choice and decode are meaningful. */
    uint8_t pixels[4 * 4 * 4];
    uint32_t i;

    for (i = 0; i < 16U; ++i)
    {
        pixels[i * 4U + 0U] = (uint8_t)(i * 17U);
        pixels[i * 4U + 1U] = (uint8_t)(255U - i * 17U);
        pixels[i * 4U + 2U] = (uint8_t)((i * 37U) & 0xFFU);
        pixels[i * 4U + 3U] = (uint8_t)(128U + (i * 5U));
    }

    return RoundTrip(pixels, 4, 4, 16);
}

static int Test1x1(void)
{
    uint8_t px[4] = {10, 20, 30, 255};

    return RoundTrip(px, 1, 1, 4);
}

static int Test3x3Odd(void)
{
    uint8_t pixels[3 * 3 * 4];
    uint32_t i;

    for (i = 0; i < 9U; ++i)
    {
        pixels[i * 4U + 0U] = (uint8_t)(i * 20U);
        pixels[i * 4U + 1U] = (uint8_t)(i * 10U);
        pixels[i * 4U + 2U] = (uint8_t)(i * 5U);
        pixels[i * 4U + 3U] = 200;
    }

    return RoundTrip(pixels, 3, 3, 12);
}

static int Test16x16Gradient(void)
{
    uint8_t pixels[16 * 16 * 4];
    uint32_t y;
    uint32_t x;

    for (y = 0; y < 16U; ++y)
    {
        for (x = 0; x < 16U; ++x)
        {
            uint8_t *px = pixels + ((size_t)y * 16U + (size_t)x) * 4U;

            px[0] = (uint8_t)(x * 16U);
            px[1] = (uint8_t)(y * 16U);
            px[2] = (uint8_t)((x + y) * 8U);
            px[3] = 255;
        }
    }

    return RoundTrip(pixels, 16, 16, 64);
}

static int TestFailurePaths(void)
{
    Buffer png;
    termage_status status;
    uint8_t px[4] = {1, 2, 3, 4};

    CHECK(Buffer_Init(&png, 0));

    status = PngEncode_RgbaToPng(NULL, 1, 1, 4, &png);
    CHECK(status == TERMAGE_STATUS_INVALID_ARGUMENT || status == TERMAGE_STATUS_ENCODE);
    CHECK(png.count == 0);

    status = PngEncode_RgbaToPng(px, 0, 1, 4, &png);
    CHECK(status == TERMAGE_STATUS_INVALID_ARGUMENT || status == TERMAGE_STATUS_ENCODE);

    status = PngEncode_RgbaToPng(px, 1, 0, 4, &png);
    CHECK(status == TERMAGE_STATUS_INVALID_ARGUMENT || status == TERMAGE_STATUS_ENCODE);

    status = PngEncode_RgbaToPng(px, 1, 1, 2, &png); /* stride too small */
    CHECK(status == TERMAGE_STATUS_INVALID_ARGUMENT || status == TERMAGE_STATUS_ENCODE);

    status = PngEncode_RgbaToPng(px, 1, 1, 4, NULL);
    CHECK(status == TERMAGE_STATUS_INVALID_ARGUMENT || status == TERMAGE_STATUS_ENCODE);

    Buffer_Destroy(&png);
    return 0;
}

static int TestStridePadding(void)
{
    /* width=2 but stride=16 (padding between rows). */
    uint8_t pixels[2 * 16];
    uint32_t y;

    memset(pixels, 0xA5, sizeof pixels);

    for (y = 0; y < 2U; ++y)
    {
        uint8_t *row = pixels + (size_t)y * 16U;

        row[0] = 1;
        row[1] = 2;
        row[2] = 3;
        row[3] = 255;
        row[4] = 5;
        row[5] = 6;
        row[6] = 7;
        row[7] = 255;
    }

    return RoundTrip(pixels, 2, 2, 16);
}

static int FastProfileRoundTrip(const uint8_t *rgba, uint32_t width, uint32_t height,
                                uint32_t stride)
{
    static const uint8_t signature[8] = {0x89U, 'P', 'N', 'G', 0x0DU, 0x0AU, 0x1AU, 0x0AU};
    Buffer fast;
    Buffer repeated;
    Buffer level6;
    Image *decoded = NULL;
    termage_status status;
    uint32_t row;

    CHECK(Buffer_Init(&fast, 0U));
    CHECK(Buffer_Init(&repeated, 0U));
    CHECK(Buffer_Init(&level6, 0U));
    CHECK(PngEncode_RgbaToPngFast(rgba, width, height, stride, &fast) == TERMAGE_STATUS_OK);
    CHECK(PngEncode_RgbaToPngFast(rgba, width, height, stride, &repeated) == TERMAGE_STATUS_OK);
    CHECK(PngEncode_RgbaToPng(rgba, width, height, stride, &level6) == TERMAGE_STATUS_OK);
    CHECK(fast.count >= sizeof signature);
    CHECK(memcmp(fast.data, signature, sizeof signature) == 0);
    CHECK(fast.count == repeated.count);
    CHECK(memcmp(fast.data, repeated.data, fast.count) == 0);
    CHECK(fast.count * 2U <= level6.count * 3U);

    status = Png_Decode(NULL, fast.data, fast.count, &decoded);
    CHECK(status == TERMAGE_STATUS_OK);
    CHECK(decoded != NULL);
    CHECK(decoded->width == width);
    CHECK(decoded->height == height);
    for (row = 0U; row < height; ++row)
    {
        CHECK(memcmp(rgba + (size_t)row * stride, decoded->pixels + (size_t)row * decoded->stride,
                     (size_t)width * 4U)
              == 0);
    }

    Image_Destroy(decoded);
    Buffer_Destroy(&level6);
    Buffer_Destroy(&repeated);
    Buffer_Destroy(&fast);
    return 0;
}

static int TestFastProfileGradient(void)
{
    uint8_t pixels[64U * 64U * 4U];
    uint32_t y;
    uint32_t x;

    for (y = 0U; y < 64U; ++y)
    {
        for (x = 0U; x < 64U; ++x)
        {
            uint8_t *pixel = pixels + ((size_t)y * 64U + x) * 4U;
            pixel[0] = (uint8_t)(x * 4U);
            pixel[1] = (uint8_t)(y * 4U);
            pixel[2] = (uint8_t)((x + y) * 2U);
            pixel[3] = (uint8_t)((x * 3U + y * 5U) & 0xFFU);
        }
    }

    return FastProfileRoundTrip(pixels, 64U, 64U, 64U * 4U);
}

static int TestFastProfileFixture(void)
{
    static const char *const paths[] = {"tests/fixtures/png/rgb_gradient.png",
                                        "../tests/fixtures/png/rgb_gradient.png",
                                        "../../tests/fixtures/png/rgb_gradient.png"};
    uint8_t *data = NULL;
    size_t size = 0U;
    size_t index;
    Image *decoded = NULL;
    termage_status status;
    int loaded = 0;

    for (index = 0U; index < sizeof paths / sizeof paths[0]; ++index)
    {
        if (File_Read(paths[index], &data, &size) == TERMAGE_STATUS_OK)
        {
            loaded = 1;
            break;
        }
    }

    CHECK(loaded != 0);
    status = Png_Decode(NULL, data, size, &decoded);
    free(data);
    CHECK(status == TERMAGE_STATUS_OK);
    CHECK(decoded != NULL);
    CHECK(FastProfileRoundTrip(decoded->pixels, decoded->width, decoded->height, decoded->stride)
          == 0);
    Image_Destroy(decoded);
    return 0;
}

static int TestFastProfileRollback(void)
{
    Buffer limited;
    const uint8_t pixel[4] = {10U, 20U, 30U, 255U};

    CHECK(Buffer_InitLimited(&limited, 0U, 9U));
    CHECK(Buffer_AppendByte(&limited, (uint8_t)'x'));
    CHECK(PngEncode_RgbaToPngFast(pixel, 1U, 1U, 4U, &limited) != TERMAGE_STATUS_OK);
    CHECK(limited.count == 1U);
    CHECK(limited.data[0] == (uint8_t)'x');
    Buffer_Destroy(&limited);
    return 0;
}

int main(void)
{
    if (TestKnown4x4() != 0)
    {
        return 1;
    }

    if (Test1x1() != 0)
    {
        return 1;
    }

    if (Test3x3Odd() != 0)
    {
        return 1;
    }

    if (Test16x16Gradient() != 0)
    {
        return 1;
    }

    if (TestStridePadding() != 0)
    {
        return 1;
    }

    if (TestFailurePaths() != 0)
    {
        return 1;
    }

    if (TestFastProfileFixture() != 0 || TestFastProfileGradient() != 0
        || TestFastProfileRollback() != 0)
    {
        return 1;
    }

    return 0;
}
