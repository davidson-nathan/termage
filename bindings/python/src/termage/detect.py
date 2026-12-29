from .enums import Protocol


def detect(context, tty_fd):
    return Protocol(context.detect(tty_fd))
