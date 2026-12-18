#include "codec.h"

#include "webp_backend.h"

/* WebPDecodeRGBA rejects animated containers, so the still path uses the
 * animation decoder to obtain the first fully composited canvas. */
static termage_status Webp_DecodeAnimatedStill(const uint8_t *data, size_t size, Image **out)
{
    WebpBackendDecoder *decoder;
    WebpBackendAnimInfo info;
    uint8_t *pixels = NULL;
    int timestamp = 0;
    termage_status status;

    decoder = Webp_Backend_AnimNew(data, size);

    if (decoder == NULL)
    {
        return TERMAGE_STATUS_DECODE;
    }

    if (!Webp_Backend_AnimGetInfo(decoder, &info) || info.canvasWidth == 0u
        || info.canvasHeight == 0u || info.canvasWidth > (uint32_t)TERMAGE_MAX_IMAGE_DIMENSION
        || info.canvasHeight > (uint32_t)TERMAGE_MAX_IMAGE_DIMENSION
        || (uint64_t)info.canvasWidth * (uint64_t)info.canvasHeight > TERMAGE_MAX_IMAGE_PIXELS
        || Webp_Backend_AnimHasMoreFrames(decoder) == 0
        || !Webp_Backend_AnimGetNext(decoder, &pixels, &timestamp) || pixels == NULL
        || info.canvasWidth > UINT32_MAX / 4u)
    {
        Webp_Backend_AnimDelete(decoder);
        return TERMAGE_STATUS_DECODE;
    }

    status =
        Image_CreateRgba(out, pixels, info.canvasWidth, info.canvasHeight, info.canvasWidth * 4u);
    Webp_Backend_AnimDelete(decoder);

    return status;
}

termage_status Webp_Decode(Context *context, const uint8_t *data, size_t size, Image **out)
{
    uint8_t *buffer;
    Image *image;
    int width;
    int height;
    int hasAnimation;
    uint64_t pixelCount;
    termage_status status;

    (void)context;

    if (out == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    if (size == 0u || size > (size_t)TERMAGE_MAX_FILE_BYTES)
    {
        return TERMAGE_STATUS_DECODE;
    }

    if (data == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    width = 0;
    height = 0;
    hasAnimation = 0;

    /* The selected backend parses the complete feature header before any
     * decode allocation. This is the common limits-before-decode seam for
     * vendored and system libwebp. */
    if (Webp_Backend_GetFeatures(data, size, &width, &height, &hasAnimation) == 0)
    {
        return TERMAGE_STATUS_DECODE;
    }

    if (width <= 0 || height <= 0 || width > TERMAGE_MAX_IMAGE_DIMENSION
        || height > TERMAGE_MAX_IMAGE_DIMENSION)
    {
        return TERMAGE_STATUS_DECODE;
    }

    pixelCount = (uint64_t)width * (uint64_t)height;

    if (pixelCount > (uint64_t)TERMAGE_MAX_IMAGE_PIXELS)
    {
        return TERMAGE_STATUS_DECODE;
    }

    /* WebPDecodeRGBA decodes the first frame of a still WebP. Animated
     * containers need the demux decoder to compose the first canvas. */
    if (hasAnimation != 0)
    {
        status = Webp_DecodeAnimatedStill(data, size, &image);

        if (status != TERMAGE_STATUS_OK)
        {
            return status;
        }

        image->sourceAnimated = true;
        *out = image;

        return TERMAGE_STATUS_OK;
    }

    buffer = Webp_Backend_DecodeRgba(data, size, &width, &height);

    if (buffer == NULL || width <= 0 || height <= 0 || width > TERMAGE_MAX_IMAGE_DIMENSION
        || height > TERMAGE_MAX_IMAGE_DIMENSION
        || (uint64_t)width * (uint64_t)height > TERMAGE_MAX_IMAGE_PIXELS)
    {
        Webp_Backend_Free(buffer);
        return TERMAGE_STATUS_DECODE;
    }

    if ((uint32_t)width > UINT32_MAX / 4U)
    {
        Webp_Backend_Free(buffer);
        return TERMAGE_STATUS_DECODE;
    }

    image = NULL;
    status = Image_CreateOwned(&image, buffer, (uint32_t)width, (uint32_t)height,
                               (uint32_t)width * 4u, false);

    if (status != TERMAGE_STATUS_OK)
    {
        Webp_Backend_Free(buffer);
        return status;
    }

    image->sourceAnimated = hasAnimation != 0;

    *out = image;

    return TERMAGE_STATUS_OK;
}

termage_status Webp_DecodeAnimation(Context *context, const uint8_t *data, size_t size,
                                    Animation **out)
{
    WebpBackendDecoder *decoder = NULL;
    WebpBackendAnimInfo info;
    Animation *animation = NULL;
    termage_status status;
    int previousTimestamp = 0;
    uint32_t produced = 0u;

    if (out == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    if (size == 0u)
    {
        return TERMAGE_STATUS_DECODE;
    }

    if (data == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    if (size > TERMAGE_MAX_FILE_BYTES)
    {
        return TERMAGE_STATUS_DECODE;
    }

    decoder = Webp_Backend_AnimNew(data, size);

    if (decoder == NULL)
    {
        return TERMAGE_STATUS_DECODE;
    }

    if (!Webp_Backend_AnimGetInfo(decoder, &info))
    {
        Webp_Backend_AnimDelete(decoder);
        return TERMAGE_STATUS_DECODE;
    }

    if (info.canvasWidth == 0u || info.canvasHeight == 0u
        || info.canvasWidth > (uint32_t)TERMAGE_MAX_IMAGE_DIMENSION
        || info.canvasHeight > (uint32_t)TERMAGE_MAX_IMAGE_DIMENSION
        || (uint64_t)info.canvasWidth * (uint64_t)info.canvasHeight > TERMAGE_MAX_IMAGE_PIXELS
        || info.frameCount == 0u || info.frameCount > 4096u)
    {
        Webp_Backend_AnimDelete(decoder);
        return TERMAGE_STATUS_DECODE;
    }

    status = Animation_Create(context, &animation);

    if (status != TERMAGE_STATUS_OK)
    {
        Webp_Backend_AnimDelete(decoder);
        return status;
    }

    /* WebP loop_count: 0 = infinite (matches our Animation loopCount). */
    (void)Animation_SetLoop(animation, info.loopCount);

    while (Webp_Backend_AnimHasMoreFrames(decoder) != 0)
    {
        uint8_t *buffer = NULL;
        int timestamp = 0;
        uint32_t delayMs;

        if (!Webp_Backend_AnimGetNext(decoder, &buffer, &timestamp) || buffer == NULL)
        {
            Animation_Destroy(animation);
            Webp_Backend_AnimDelete(decoder);
            return TERMAGE_STATUS_DECODE;
        }

        if (timestamp < previousTimestamp)
        {
            Animation_Destroy(animation);
            Webp_Backend_AnimDelete(decoder);
            return TERMAGE_STATUS_DECODE;
        }

        delayMs = (uint32_t)(timestamp - previousTimestamp);
        previousTimestamp = timestamp;

        if (produced >= 4096u)
        {
            Animation_Destroy(animation);
            Webp_Backend_AnimDelete(decoder);
            return TERMAGE_STATUS_DECODE;
        }

        /* buffer is owned by the decoder until the next GetNext/Delete. */
        if (info.canvasWidth > UINT32_MAX / 4U)
        {
            Animation_Destroy(animation);
            Webp_Backend_AnimDelete(decoder);
            return TERMAGE_STATUS_DECODE;
        }

        status = Animation_FeedFrame(animation, buffer, info.canvasWidth, info.canvasHeight,
                                     info.canvasWidth * 4u, delayMs);

        if (status != TERMAGE_STATUS_OK)
        {
            Animation_Destroy(animation);
            Webp_Backend_AnimDelete(decoder);
            return status;
        }

        {
            WebpBackendFrameMeta meta;

            if (Webp_Backend_AnimGetFrameMeta(decoder, produced + 1u, &meta) && meta.valid
                && meta.width > 0u && meta.height > 0u)
            {
                (void)Animation_SetLastFrameSource(animation, meta.x, meta.y, meta.width,
                                                   meta.height, meta.dispose, meta.blend);
            }
        }

        produced += 1u;
    }

    Webp_Backend_AnimDelete(decoder);

    if (produced == 0u)
    {
        Animation_Destroy(animation);
        return TERMAGE_STATUS_DECODE;
    }

    *out = animation;
    return TERMAGE_STATUS_OK;
}
