from setuptools import setup

setup(cffi_modules=["src/termage/_build_ffi.py:ffibuilder"])
