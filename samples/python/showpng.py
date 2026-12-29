import sys

import termage


def main():
    if len(sys.argv) < 2:
        raise SystemExit("usage: showpng.py IMAGE [COLUMNS]")
    cols=int(sys.argv[2]) if len(sys.argv)>2 else 0
    with termage.Context(termage.Config(write_fd=1)) as context:
        image=context.load_file(sys.argv[1])
        try:
            context.detect(0)
            context.draw(image,termage.Placement(cols=cols))
            context.flush()
        finally:
            image.close()

if __name__=="__main__":
    main()
