import termage


def test_surface_round_trip():
    ctx=termage.Context(termage.Config(write_fn=lambda data: None))
    surface=ctx.surface()
    surface.set_occlusions([])
    surface.clear()
    assert set(surface.stats)=={"frames","bytes_written","write_ns","packets"}
    surface.close(); surface.close(); ctx.close()
