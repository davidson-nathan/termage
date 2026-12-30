import pytest
import termage
from termage.errors import _ERRORS


def test_all_statuses_map_to_termage_errors():
    statuses = termage.ffi.typeof("termage_status").elements
    assert set(_ERRORS) == set(statuses) - {termage.lib.TERMAGE_STATUS_OK}
    assert _ERRORS[termage.lib.TERMAGE_STATUS_STALE] is termage.TermageStaleError
    assert all(issubclass(cls,termage.TermageError) for cls in _ERRORS.values())
    assert issubclass(termage.TermageError,Exception)

def test_config_context_close():
    seen=[]
    cfg=termage.Config(write_fn=lambda data: seen.append(data))
    ctx=termage.Context(cfg)
    assert ctx.protocol() == 0
    ctx.close(); ctx.close(); ctx.__del__()

def test_callback_failure_is_captured():
    ctx=termage.Context(termage.Config(write_fn=lambda _: (_ for _ in ()).throw(RuntimeError("bad"))))
    try:
        with pytest.raises(termage.TermageIoError):
            ctx.probe_begin()
    finally:
        ctx.close()

def test_config_field_contract():
    names=("write_fd","write_fn","probe_timeout_ms","protocol_override","color_depth_hint",
           "background_rgba","sixel_dither","cell_resolution","cell_dither","blockfit_grid","blockfit_glyphs")
    assert tuple(termage.Config.__dataclass_fields__) == names
    c_fields=tuple(termage.ffi.typeof("termage_config").fields)
    assert tuple(name for name, _ in c_fields) == (
        "write_fd","write_fn","write_user_data","probe_timeout_ms","protocol_override",
        "color_depth_hint","background_rgba","sixel_dither","cell_resolution","cell_dither",
        "blockfit_grid","blockfit_glyphs")

def test_protocol_setters():
    with termage.Context(termage.Config(protocol_override=1)) as ctx:
        with pytest.raises(termage.TermageInvalidArgumentError):
            ctx.set_protocol_preferred(termage.Protocol.NONE)
        ctx.set_protocol_preferred(termage.Protocol.SIXEL)
        ctx.set_protocol_auto()
        assert ctx.protocol() == termage.Protocol.NONE
