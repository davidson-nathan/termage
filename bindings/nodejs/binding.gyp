{
  "targets": [{
    "target_name": "termage",
    "sources": ["src/addon.c", "src/context.c", "src/write.c", "src/image.c", "src/surface.c", "src/detect.c", "src/anim.c", "csrc/termage.c"],
    "include_dirs": ["csrc"],
    "defines": ["NAPI_VERSION=8"],
    "cflags": ["-std=c17"],
    "libraries": ["-lm"]
  }]
}
