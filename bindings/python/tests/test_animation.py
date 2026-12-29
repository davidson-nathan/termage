from pathlib import Path

import termage

ROOT=Path(__file__).resolve().parents[3]/"tests/fixtures"

def test_finite_animation_metadata():
    ctx=termage.Context(termage.Config(
        write_fn=lambda data: 0,
        protocol_override=termage.Protocol.HALFBLOCK,
    ))
    try:
        anim=termage.Animation.load(ctx,(ROOT/"gif/animated.gif").read_bytes())
        assert anim.frame_count>0 and all(anim.size)
        due=anim.play(0)
        assert due>=0
        anim.tick(due)
        anim.close()
    finally: ctx.close()

def test_stream_queue_configuration():
    ctx=termage.Context()
    try:
        anim=termage.Animation.create(ctx)
        anim.set_options(queue_depth=2)
        anim.feed_frame(bytes([0,0,0,255]),1,1,4,20)
        anim.end_stream()
        anim.close()
    finally: ctx.close()
