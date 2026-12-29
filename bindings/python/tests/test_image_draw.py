from pathlib import Path

import pytest
import termage

FIXTURES=Path(__file__).resolve().parents[3]/"tests/fixtures/png"

@pytest.mark.parametrize("path",sorted(FIXTURES.glob("*.png")))
def test_load_png(path):
    ctx=termage.Context()
    try:
        image=ctx.load_file(path,"png")
        assert all(n>0 for n in image.size)
        image.close()
    finally: ctx.close()

def test_create_rgba_lifetime():
    ctx=termage.Context()
    image=ctx.create_rgba(bytes([255,0,0,255]),1,1)
    ctx.close()
    assert image.size==(1,1)
    image.close()
