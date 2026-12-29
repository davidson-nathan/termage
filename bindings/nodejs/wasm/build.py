#!/usr/bin/env python3
"""Build the browser module with Emscripten. Run from any directory."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import shutil
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--emcc', default='emcc')
    parser.add_argument('--jobs', type=int, default=8)
    parser.add_argument('--link-only', action='store_true', help='Relink previously compiled objects')
    args = parser.parse_args()
    build = HERE / 'build'
    build.mkdir(exist_ok=True)
    # Resolve the version independently of any stale generated header in include/.
    local_include = build / 'include'
    local_include.mkdir(exist_ok=True)
    for header in ['termage.h', 'termage_version.h']:
        shutil.copyfile(ROOT / 'include' / header, local_include / header)
    version_script = ROOT / 'scripts/version.sh'
    version = subprocess.check_output(['sh', str(version_script), 'full'], text=True).strip()
    subprocess.run(['sh', str(version_script), 'generate', 'c-header',
                    str(local_include / 'termage_version_generated.h'), version], check=True)
    output = HERE / 'generated'
    output.mkdir(exist_ok=True)
    # Keep the WebP decode source list aligned with the native CMake build.
    cmake = (ROOT / 'CMakeLists.txt').read_text()
    webp_list = re.search(r'set\(TERMAGE_WEBP_SOURCES\s+(.*?)\)', cmake, re.S)
    if not webp_list:
        raise RuntimeError('Cannot locate TERMAGE_WEBP_SOURCES')
    webp = [ROOT / p for p in re.findall(r'\$\{CMAKE_CURRENT_SOURCE_DIR\}/([^"\s]+)', webp_list[1])]
    if not webp:
        raise RuntimeError('Empty WebP source list')
    # The browser target uses the common and Emscripten-compatible POSIX providers.
    entries = (ROOT / 'src/platform/sources.txt').read_text().splitlines()
    sources = []
    for entry in entries:
        if not entry or entry.startswith('#'):
            continue
        provider, path = entry.split(' ', 1)
        if provider in ('common', 'posix'):
            sources.append(ROOT / path)
    sources += [ROOT / 'vendor/miniz/miniz.c',
        ROOT / 'vendor/jpeg/stb_image_impl.c'] + webp + [HERE / 'src/bridge.c']
    includes = ['include', 'src', 'src/core', 'src/backends', 'src/codec', 'src/detect',
                'src/passthrough', 'vendor/miniz', 'vendor/jpeg', 'vendor/webp']
    flags = ['-O2', '-std=c17', '-D_DEFAULT_SOURCE=1', '-DMINIZ_NO_STDIO',
             f'-ffile-prefix-map={ROOT}=.']
    flags += ['-I' + str(local_include)] + ['-I' + str(ROOT / path) for path in includes]

    def compile_source(item):
        index, source = item
        obj = build / f'{index:03d}-{source.stem}.o'
        subprocess.run([args.emcc, *flags, *(['-DHAVE_CONFIG_H'] if source in webp else []),
                        '-c', str(source), '-o', str(obj)], check=True)
        return str(obj)

    if args.link_only:
        objects = [str(build / f'{i:03d}-{source.stem}.o') for i, source in enumerate(sources)]
    else:
        with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
            objects = list(pool.map(compile_source, enumerate(sources)))
    exports = ['malloc', 'free', 'tm_context_create', 'tm_context_value', 'tm_context_destroy',
               'tm_draw', 'tm_origin', 'tm_animation_play', 'tm_animation_push',
               'termage_version', 'termage_status_string', 'termage_image_load',
               'termage_image_create_rgba', 'termage_image_get_size', 'termage_image_destroy',
               'termage_flush', 'termage_clear_screen', 'termage_animation_create',
               'termage_animation_destroy', 'termage_animation_load_gif',
               'termage_animation_load_webp', 'termage_animation_get_size',
               'termage_animation_get_frame_count', 'termage_animation_get_frame_delay',
               'termage_animation_get_frame_pixels', 'termage_animation_feed_frame',
               'termage_animation_tick', 'termage_animation_stop', 'termage_animation_set_loop',
               'termage_animation_end_stream']
    for environment, directory, filename, extra in [
        ('web,worker', output, 'termage.mjs', []),
        ('node', output / 'node', 'termage.mjs', []),
        ('web,worker', output, 'embedded.mjs', ['-sSINGLE_FILE=1', '-sSINGLE_FILE_BINARY_ENCODE=0']),
    ]:
        directory.mkdir(exist_ok=True)
        generated = directory / filename
        subprocess.run([args.emcc, '-O2', *objects, '--no-entry', '-sMODULARIZE=1', '-sEXPORT_ES6=1',
            '-sEXPORT_NAME=createTermageModule', '-sENVIRONMENT=' + environment,
            '-sALLOW_MEMORY_GROWTH=1', '-sFILESYSTEM=0',
            '-sEXPORTED_FUNCTIONS=' + '[' + ','.join('"_' + x + '"' for x in exports) + ']',
            '-sEXPORTED_RUNTIME_METHODS=["UTF8ToString","HEAPU8","HEAP32","HEAPU32","HEAPU64"]',
            *extra, '-o', str(generated)], check=True)
        glue = generated.read_text()
        loader = 'async function getWasmBinary(binaryFile){'
        if glue.count(loader) != 1:
            raise RuntimeError(f'Cannot locate the WebAssembly binary loader in {generated}')
        glue = glue.replace(
            loader,
            loader + 'if(Module["wasmBinary"])return Module["wasmBinary"];',
            1,
        )
        streaming = 'async function instantiateAsync(binary,binaryFile,imports){if(!binary)try{'
        if streaming in glue:
            glue = glue.replace(
                streaming,
                'async function instantiateAsync(binary,binaryFile,imports){'
                'if(!binary&&!Module["wasmBinary"])try{',
                1,
            )
        elif environment == 'web,worker' and filename == 'termage.mjs':
            raise RuntimeError(f'Cannot locate the streaming instantiator in {generated}')
        generated.write_text(glue)
    (HERE / 'version.mjs').write_text(f'export const buildVersion = {json.dumps(version)};\n')


if __name__ == '__main__':
    main()
