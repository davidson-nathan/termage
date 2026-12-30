"""Deterministic synthetic images for quality comparisons."""
from PIL import Image, ImageDraw


def generate(directory):
    directory.mkdir(parents=True, exist_ok=True)
    size = (512, 256)
    images = {}
    gradient = Image.new("RGB", size)
    gradient.putdata([(round(x*255/(size[0]-1)),)*3
                      for y in range(size[1]) for x in range(size[0])])
    images["gradient"] = gradient
    edges = Image.new("RGB", size, (120, 120, 120))
    draw = ImageDraw.Draw(edges)
    draw.polygon([(0,255),(511,0),(511,255)], fill=(210,210,210))
    draw.line([(0,0),(511,255)], fill=(10,10,10), width=2)
    images["edges"] = edges
    colors = Image.new("RGB", size, (255,0,0))
    ImageDraw.Draw(colors).rectangle((256,0,511,255), fill=(0,130,0))
    images["similar-luminance"] = colors
    checker = Image.new("RGB", size)
    d = ImageDraw.Draw(checker)
    for y in range(0,256,8):
        for x in range(0,512,8):
            if (x//8+y//8)%2: d.rectangle((x,y,x+7,y+7), fill="white")
    images["checker"] = checker
    paths = []
    for name, image in images.items():
        path = directory/(name+".png")
        image.save(path)
        paths.append(path)
    return paths
