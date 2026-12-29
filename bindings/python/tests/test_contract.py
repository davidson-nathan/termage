import termage


def test_binding_contract():
    frame0 = bytes((255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 0, 255))
    frame1 = bytes(
        (0, 255, 255, 255, 255, 0, 255, 255, 255, 255, 255, 255, 0, 0, 0, 255)
    )
    context = termage.Context(termage.Config(write_fd=-1, protocol_override=1))
    image = animation = None
    try:
        assert context.probe_read_passthrough(0) == b""
        try:
            context.load(b"not a gif", "gif")
            raise AssertionError("invalid GIF unexpectedly decoded")
        except termage.TermageDecodeError:
            pass
        image = context.create_rgba(frame0, 2, 2, 8)
        assert image.size == (2, 2)
        animation = termage.Animation.create(context)
        animation.feed_frame(frame0, 2, 2, 8, 40)
        animation.feed_frame(frame1, 2, 2, 8, 0)
        animation.set_loop(2)
        assert animation.frame_count == 2
        assert animation.size == (2, 2)
        assert animation.frame_delay(0) == 40
        assert animation.frame_delay(1) == 100
        pixels, stride, width, height = animation.frame_pixels(1)
        assert (pixels, stride, width, height) == (frame1, 8, 2, 2)
        animation.stop()
        context.set_protocol_preferred(termage.Protocol.SIXEL)
        context.set_protocol_auto()
        assert context.protocol() == termage.Protocol.NONE
    finally:
        if animation:
            animation.close()
        if image:
            image.close()
        context.close()
